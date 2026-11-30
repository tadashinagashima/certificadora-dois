# Firmware

O [firmware da placa](../firmware/principal/src/main.cpp) e o [simulador](../firmware/simulador/main.cpp) compartilham `SerialGame`, `BoardApp`, o filtro de sensores e os cinco módulos C++14. O [terminal Python](../firmware/terminal.py) usa o mesmo protocolo para controlar os dois e gravar PGNs no computador.

## Compilar o simulador

Siga os [comandos de compilação e demonstração](../README.md#demonstração-sem-placa). O executável C++14 também aceita o protocolo bruto em stdin/stdout. Use o terminal Python para gravar os PGNs.

## Compilar e gravar o ESP32

Alvo: ESP32 clássico/ESP-WROOM-32, DevKit V1 de 30 pinos; CPU 240 MHz, flash 4 MiB QIO/80 MHz, partições `default.csv`, sem PSRAM. PlatformIO Core **6.2.0**, pioarduino **55.03.312**, Arduino-ESP32 **3.3.12** / IDF **5.5.5**. O cabeçalho DIO do bootloader QIO é esperado. O [platformio.ini](../firmware/principal/platformio.ini) usa as cinco bibliotecas locais por `symlink://` e baixa U8g2 2.36.18 para o OLED SSD1315.

Na raiz, com Python 3.13; preparar o ambiente uma vez:

```powershell
python -m venv --without-scm-ignore-files firmware/principal/build/venv
$python = '.\firmware\principal\build\venv\Scripts\python.exe'
$env:PLATFORMIO_CORE_DIR = Join-Path (Get-Location) 'firmware/principal/build/platformio-core'
$env:PYTHONIOENCODING = 'utf-8'
& $python -m pip install 'platformio==6.2.0'
& $python -m platformio run --project-dir firmware/principal --environment esp32
& $python -m serial.tools.list_ports -v
```

Em sessões seguintes, redefinir as variáveis sem recriar o ambiente. A primeira compilação baixa o toolchain/core. Substituir COM9 pela porta encontrada; upload substitui o programa da placa:

```powershell
& $python -m platformio run --project-dir firmware/principal --environment esp32 --target upload --upload-port COM9
& $python firmware/terminal.py --port COM9
```

Feche outros monitores que ocupem a porta. O ambiente PlatformIO já contém pySerial. Para rodar o terminal em outro ambiente Python, instale `python -m pip install pyserial==3.5`. A aplicação física preserva a pilha de 32 KiB do `loopTask` e o watchdog.

## Operar pelo terminal

O terminal abre na posição e na modalidade atuais. Os atalhos numéricos dispensam Enter. A tecla **4** alterna entre dois jogadores e máquina de pretas. Para iniciar um tutorial, pressione **2** e o número da lição. A tecla 6 permite editar os nomes a qualquer momento durante a partida. O letreiro e o PGN usam esses nomes. Cada nome aceita até 24 caracteres ASCII e o terminal simplifica acentos.

Monte a posição desenhada com A1 embaixo à esquerda. R, D, T, B, C e P representam rei, dama, torre, bispo, cavalo e peão. Maiúsculas são brancas. A placa reconhece a ocupação inicial e indica prontidão em verde quando os LEDs estão instalados. A cor e a identidade das peças devem ser conferidas por quem as monta.

**No turno humano, mova as peças e confirme com Enter.** No roque, termine o movimento do rei e da torre. No en passant, retire também o peão ultrapassado. Duas leituras consecutivas do pouso na última fileira já abrem a escolha de promoção, no início dos 500 ms. Substitua-o e pressione **D** (dama), **T** (torre), **B** (bispo) ou **C** (cavalo). A tecla pode ser minúscula. Durante a escolha, Enter vazio mantém a seleção aberta. Os atalhos numéricos e `?` continuam disponíveis. Para digitar um comando que começa com uma letra de peça, comece com barra, por exemplo `/tecnico` ou `/tutorial roque`, e finalize com Enter. A barra protege toda a linha da seleção imediata. Se a ocupação já estiver estável, a tecla conclui o lance imediatamente. Se escolher enquanto a casa estiver vazia, o sistema guarda a escolha até o pouso estável.

| Mensagem | Ação na mesa |
| --- | --- |
| **Corrija na mesa** | Ajuste a peça na mesa. Confirme o novo gesto no turno humano. Na resposta da máquina, siga o destino indicado. |
| **Complete o movimento** | Termine o gesto. Se já pressionou Enter, a confirmação continua pendente. |
| **Aguarde** | Mantenha as peças no destino enquanto a leitura estabiliza. |
| **Confira a captura** | Erga a peça que capturou, deixe a casa livre por um instante e recoloque-a no mesmo destino. O sistema reavalia após o pouso. Os OLEDs indicam o gesto e destacam os destinos possíveis no mapa. Você também pode ajustar o destino diretamente. Voltar à posição oficial cancela a tentativa. |
| **Reponha a posição** | Após perda de leitura, refaça a última posição aceita, inclusive a peça capturada. O terminal mostra as divergências. Aguarde o verde antes de tentar outro lance. |

| Comando no terminal | Efeito |
| --- | --- |
| Enter / `confirm` | Solicita a validação do lance montado. |
| 1 / `status`, 3 / `pgn` | Consulta posição e sensores ou exibe o PGN. `tecnico` inclui FEN, leituras e diagnóstico dos OLEDs. |
| **4** | Alterna entre dois jogadores e máquina de pretas, preservando posição e histórico da partida. Em uma lição, abre uma partida inicial contra a máquina. |
| 6 / `nomes` | Edita os nomes dos jogadores. |
| 2 / `tutorial` | Lista as lições. Também aceita `tutorial roque`, `tutorial promocao` e `tutorial en-passant`. |
| `repetir` | Remonta a lição atual do primeiro passo. No protocolo, `tutorial restart`. |
| `new` | Abre outra partida. Se a atual tiver lances, encerre-a e aguarde a gravação do PGN. |
| `finish` / `resign white` / `resign black` | Encerra com `*` ou registra abandono e oferece o PGN ao computador. |
| `pasta CAMINHO` / `save` | Corrige o destino local e repete a gravação pendente. O arquivo pendente deve ser salvo antes de trocar de sessão. |
| `oled 100` / `oled 400` | Na placa, seleciona a frequência de Wire1 em kHz. Os OLEDs iniciam a 400 kHz. `oled 100` seleciona 100 kHz até outra seleção ou reinicialização. |
| `metrics` | Na placa, consulta memória, varreduras e falhas, mudanças brutas, maiores intervalos entre leituras completas, pares de buffers enviados, estado do áudio, falhas, recuperações, último erro e maior tempo de leitura e codificação de um bloco. |
| `som` | Na aplicação física, solicita o próximo efeito e imprime o nome. Se o áudio estiver indisponível, permite uma nova tentativa. |
| `?` / `sair` | Mostra a ajuda ou fecha a conexão. |

Na vez das pretas em modo máquina, execute a origem e o destino indicados. Remova a vítima em uma captura e use a peça anunciada se houver promoção. A resposta entra automaticamente no PGN após 500 ms de estabilidade e a identificação do lance indicado. Uma peça ainda na mão, um pouso diferente e uma captura sem evidência suficiente mantêm a posição oficial.

### Roteiro de apresentação

As duas primeiras cenas usam a mesma partida. Cada tutorial começa com sua própria montagem. No simulador, `sync` monta a posição pedida. Para mover, use `lift CASA` e `place CASA`. Enter em uma linha vazia ou `confirm` solicita a confirmação dos lances comuns. Na placa, faça as mesmas ações com as peças. O desenho do terminal mostra a posição oficial mesmo durante a reposição.

| Cena e montagem | Ações | O que mostrar |
| --- | --- | --- |
| Dois jogadores, posição inicial | Leve E2 a E5 e pressione Enter. Corrija diretamente de E5 para E4 e confirme. | A rejeição conserva a vez das brancas e o histórico sem lances. O lance válido aparece como `1. e4 *`. |
| Máquina, mesma partida | Pressione **4**. Execute a resposta preta destacada e aguarde o registro automático. Digite `finish`. | Confira a vez das brancas e o lance preto no PGN. |
| `tutorial roque`. Reis em E1/E8 e torres em A1/H1/A8/H8 | Mova E1–G1 **e** H1–F1, depois Enter. Mova E8–C8 **e** A8–D8, depois Enter. | Rei e torre compartilham um lance. O lado do roque muda e a consulta em RAM mostra `1. O-O O-O-O *`. |
| `tutorial promocao`. Brancas com rei E1 e peão A7, pretas com rei H8 | Substitua o peão A7 por uma torre branca em A8. Pressione apenas `t`. | A torre recém-promovida dá xeque na oitava fileira. Confira `a8=R+`. |
| `tutorial en-passant`. Brancas com rei E1 e peão E5, pretas com rei A8 e peão D7 | Avance D7–D5 e confirme. Agora mova E5–D6, pressione Enter com o peão preto ainda em D5 e depois retire-o. | A captura termina em uma casa antes vazia. A retirada conclui `exd6` automaticamente. Use `repetir` para remontar. |

É possível trocar ou repetir uma lição em andamento. Ao completar o último passo, os OLEDs mostram o fim da lição. O histórico fica disponível para consulta em RAM até a troca de sessão. Para abrir uma lição depois de jogar uma partida comum com lances registrados, encerre e salve a partida.

### Ouvir e avaliar os efeitos

Ouça a bolha isolada e depois procure o mesmo som na captura. O lance comum é um clique, o roque passa como um sopro e o en passant termina em pop. A promoção ganha brilho, o xeque recebe um alerta e o sino do mate deixa uma cauda mais longa. A lição termina com um ta-dá em metais. [Bolha da captura](preview/bolha.flac) · [Dez cenas com os onze efeitos](preview/sons-cartum.flac) · [Arquivos de origem e licenças](../firmware/samples/CREDITS.md)

No vídeo de 16,12 s, a cena de captura começa em 0,80 s, a promoção com captura e xeque em 5,60 s, o mate em 7,80 s e a conclusão da lição em 11,32 s. Os dois buffers de imagem vêm do renderizador do firmware em partidas simuladas. O áudio é reconstruído dos bits HIGH do codificador PWM e passa por um filtro de 30 Hz para retirar a componente contínua na escuta no computador. O volume e o timbre no headset dependem da montagem. [Vídeo dos dois OLEDs](preview/sons-do-tabuleiro.mp4)

Aplicação e diagnóstico compartilham 11 gravações mono a 24 kHz, com 87.876 bytes em flash. O clique do lance dura 59 ms e sua principal frequência está em 1,78 kHz. A bolha dura 131 ms e o sino do mate, 839 ms. Na preparação das amostras, os sons menos audíveis no headset receberam mais energia entre 1 e 3 kHz. O ESP32 lê diretamente a largura de pulso de cada amostra. A polarização acompanha o envelope, e o primeiro e o último valor de cada gravação são zero.

O I²S serializa quatro períodos PWM de 64 bits por amostra (portadora nominal de 96 kHz). A soma dos tempos HIGH corresponde ao valor do byte, entre 0 e 255 em 256 tempos de bit. Só DOUT chega ao GPIO25, configurado como saída digital. Os clocks ficam internos. [I²S no ESP-IDF 5.5.5](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32/api-reference/peripherals/i2s.html)

No mesmo lance, se uma atualização cruzar dois marcos, o áudio termina a amostra anterior antes de emitir a próxima. Durante uma partida em andamento, uma nova tentativa física ou a perda da leitura cancela os marcos pendentes, inclusive se as peças voltarem logo depois. Após o lance final, a sequência continua enquanto a mesa é recolhida. O encerramento manual tem prioridade sobre a repetição do lance.

A tarefa do núcleo 0 lê e codifica 48 amostras por bloco (2 ms). Três buffers DMA de 1.536 bytes ocupam 4.608 bytes, além dos descritores e da pilha de 4.096 bytes da tarefa. O evento mais recente entra no próximo bloco gerado. Uma transição de 2 ms parte do último duty produzido para suavizar a troca. Até três blocos enfileirados e um em preparação podem precedê-la. O laço da matriz e dos OLEDs continua durante a escrita. Após o efeito, a tarefa drena quatro blocos de zeros, fixa o GPIO em LOW, para o transmissor e dorme.

**Falha e retorno.** Uma escrita parcial ou com timeout corta a saída, descarta o efeito interrompido e libera o canal. O reprodutor tenta reabrir uma vez automaticamente. Se a falha persistir antes de concluir e drenar um novo efeito, o áudio fica em LOW e aguarda um pedido explícito com `som` (ou `s` no diagnóstico). A partida continua. Em `metrics`, `audio` informa a disponibilidade, `audio_faults` conta falhas, `audio_recoveries` conta reaberturas bem-sucedidas e `audio_error` conserva o último código de erro do ESP-IDF. O nome impresso por `som` identifica o efeito solicitado.

#### Avaliação no protótipo

Com a partida inicial montada, levante E2, aguarde e devolva o peão. Os avisos de conferência e correção devem permanecer silenciosos. Execute E2–E5 e pressione Enter para ouvir a rejeição. Corrija para E4 e confirme. Pressione **4** e execute a resposta indicada. Confira a mudança de vez e o registro sem pressionar Enter. Pressione **4** novamente para voltar a dois jogadores.

Para ouvir cada amostra isoladamente, use `som`. Para conferir o comportamento integrado, execute o tutorial de promoção do roteiro e recolha as peças assim que o sistema registrar a torre. A sequência de promoção, xeque e conclusão deve prosseguir nos OLEDs e no alto-falante. `tecnico` informa os endereços e a disponibilidade das telas. `metrics` permite confrontar falhas da matriz e do áudio com o que ocorreu na mesa.

### Cenas dos OLEDs

![No xeque-mate, as grades se fecham em torno do rei e a coroa aparece no painel do vencedor](preview/mate.gif)

As prévias foram extraídas dos dois buffers de 128×64 do renderizador do firmware, com a fonte U8g2 e posições do simulador. A amostragem é de 40 ms. A tela esquerda corresponde a 0x3D e a direita a 0x3C. A taxa efetiva no vidro depende do volume de pixels enviados e da frequência de Wire1.

| Durante o jogo | Na apresentação |
| --- | --- |
| [Partida e captura](preview/partida.gif) · [Xeque](preview/xeque.gif) · [Xeque-mate](preview/mate.gif) | Origem e destino em maiúsculas. No xeque, um pulso localiza o rei ameaçado. No mate, duas grades se fecham e a coroa identifica o vencedor. |
| [Roque](preview/roque.gif) · [Promoção guiada](preview/promocao.gif) · [Promoção da máquina](preview/promocao-maquina.gif) · [En passant](preview/en-passant.gif) | O mapa indica origem e destino. A segunda tela orienta o gesto e exibe o lance registrado. |
| [Conferir captura](preview/captura.gif) · [Corrigir lance](preview/correcao.gif) · [Repor após falha](preview/reposicao.gif) | O jogador pode esclarecer a captura ou ajustar o lance diretamente. Se a matriz perder a leitura, o mapa orienta a reposição. |

No simulador, demonstre o esclarecimento com `new ambiguous`, `sync`, `lift a1` e Enter. O tabuleiro só sabe que a torre saiu de A1. Erga e recoloque em B1 com `lift b1` e `place b1`. A confirmação pendente registra a captura. O PGN registra `Rxb1`. Para demonstrar mate, parta de `new` e `sync` e execute F2–F3, E7–E5, G2–G4 e D8–H4, confirmando cada lance.

## Da leitura à confirmação

- **Aquisição.** Wire lê o MCP23017 a 100 kHz, com 300 µs de acomodação por coluna. A inicialização e a recuperação ativam os pull-ups internos das oito colunas para estabilizar os pinos liberados durante a leitura dos dois portos. As linhas mantêm os pull-ups externos de 47 kΩ. A varredura é agendada a cada 25 ms. Dois quadros completos consecutivos com o mesmo nível em uma casa qualificam a transição dessa casa. Um contato oscilante não atrasa a atualização dos vizinhos.
- **Gesto.** A estabilidade de 500 ms é contada desde a última mudança filtrada. Como toda saída da origem altera esse quadro, um único relógio cobre o gesto. Enter verifica a próxima leitura e aproveita a estabilidade já acumulada. Uma divergência entre leitura bruta e filtrada mantém a confirmação pendente. A aplicação vincula o Enter à ocupação da tentativa. Devolver a peça à origem cancela a intenção, inclusive ao levantar outra peça no mesmo quadro. Com a mesa estável, uma correção ainda ilegal mantém o vermelho. Uma configuração legal permite confirmar com verde. Só o lance registrado muda a vez.
- **Captura.** A vítima pode sair primeiro. O pouso precisa ocorrer com a origem livre em um único destino legal. Uma vacância de uma só varredura fica como indício: se ela competir com um pouso qualificado em outra casa legal, os OLEDs pedem para erguer e recolocar a peça no destino. Um indício isolado nunca escolhe a casa. Ao sair de uma casa intermediária, o interpretador descarta os pousos e os indícios breves do trajeto anterior. Após uma tentativa rejeitada pelo controle, a conferência considera os pousos da correção. Ao qualificar o pouso solicitado, o OLED passa a CONFIRMANDO. O registro ainda aguarda a estabilidade do mesmo gesto.
- **Recuperação.** Uma correção é avaliada em relação à posição oficial. Isso permite corrigir deslocamento, sobreposição e destino sem refazer o lance inteiro. Se mudar de captura para um lance comum, devolva também a vítima à sua casa. Reeds indicam ocupação e cabe ao jogador conferir a identidade das peças. Após mais de 100 ms sem amostra, o filtro reinicia a contagem e descarta evidência que atravessou a lacuna. Se as 64 transições do histórico forem esgotadas, o controle reavalia o ponto de chegada. Uma falha do MCP descarta o quadro inteiro e suspende a confirmação. A interrupção cancela o Enter pendente e a escolha da promoção. A próxima varredura tenta reinicializar o expansor uma vez. Se a leitura completa voltar em até 100 ms desde o último quadro válido, o controle reavalia a chegada, com evidência de captura zerada. Se a tentativa falhar ou o intervalo exceder 100 ms, a mesa precisa reencontrar a ocupação oficial estável. Durante a indisponibilidade, a placa tenta o MCP a cada segundo.
- **Som e LEDs.** Verde acompanha a prontidão, amarelo a espera e vermelho a correção. A promoção, a captura e a ameaça seguem os instantes do portal, do impacto e da animação do rei. Erguer e devolver uma peça ou manter um gesto incompleto dá apenas orientação visual. A conferência soa ao pedir o destino de uma captura ou a escolha humana da promoção. A correção soa ao rejeitar uma solicitação ou ao perder a confiabilidade da aquisição. A sequência de mate ou conclusão de lição continua mesmo se as peças forem recolhidas. Uma nova sessão encerra a sequência anterior. A tarefa de áudio envia PWM por DMA e comuta o pino para LOW após drenar a saída. Um evento novo pode substituir o som em curso.
- **OLEDs.** Dois buffers do mesmo instante permanecem fixos até o fim do envio. O driver intercala blocos de até 32 bytes a 100 kHz ou 64 bytes a 400 kHz, envia diferenças e atualiza o cache após ACK. Cada transação tem timeout de 12 ms. Um painel que volta a responder é reinicializado e recebe as oito páginas antes de acender. A sondagem ocorre a cada três segundos. `tecnico` mostra frequência, endereço e estado. `oled_frames` conta uma composição quando os dois painéis permaneceram disponíveis e concluíram seus buffers, incluindo os trechos idênticos já presentes no cache. Com apenas um painel, ele continua a orientar o jogo e o contador de pares para. O renderizador agenda até 25 composições por segundo.

## Registro e protocolo

O registro gera SAN na posição anterior e verifica a posição resultante antes de avançar a partida. A THC avalia legalidade, xeque, mate, afogamento e material insuficiente. A posição inicial de uma lição segue nas etiquetas `SetUp` e `FEN`. O limite do registro é de 8192 bytes de texto de lances.

O cabeçalho PGN registra o local `UTFPR-CP`, a rodada `?` e a data local do computador no início da sessão, no formato `YYYY.MM.DD`. O terminal envia a data automaticamente ao abrir uma partida ou lição. Ao se conectar a uma sessão já iniciada pela placa e ainda sem data, usa o tempo transcorrido informado por `hello` em `DATE_AGE_MS` para recuperar o dia de início. Uma reconexão ou virada de dia preserva a data registrada.

`White` e `Black` usam os nomes informados durante a partida, com `Jogador 1` e `Jogador 2` como padrões. Nas partidas convencionais, a atribuição das pretas acompanha os lances efetivamente aceitos. Até o primeiro lance preto, o modo selecionado define o adversário. Se apenas a máquina jogou de pretas, o registro indica `Partida contra a máquina` e `Máquina (THC)`. Se apenas a pessoa jogou de pretas, indica `Partida local`. Se ambos jogaram, indica `Partida mista` e lista os dois no campo `Black`, por exemplo `Bia:Máquina (THC)`. Uma alternância sem lance preto não acrescenta um participante. O evento de uma lição identifica o tutorial pelo nome.

Ao encerrar uma partida convencional, o terminal recebe `SAVE_PENDING ID BYTES CRC32`, solicita `pgn ID` e confere tamanho e CRC antes de publicar um novo arquivo em `build/partidas/`. Só então devolve `saved ID`. Se a gravação falhar, mantenha a placa alimentada e use `pasta CAMINHO` e `save`. Um reset descarta a partida ainda em RAM. Em Linux e macOS, use uma pasta em volume com suporte a links físicos.

O protocolo 6 usa USB a 115200 baud, 8N1, comandos ASCII terminados por LF ou CRLF e respostas encerradas por `DONE`. `hello` devolve `PROTOCOL 6`. As teclas e os campos de interface `promotion`, `TARGET` e `CPU` usam as iniciais portuguesas. Por exemplo, `CPU b2>a1=D` indica dama e o PGN registra `bxa1=Q`. SAN, FEN e PGN seguem a notação internacional. Atualize firmware e terminal juntos. O simulador usa o mesmo protocolo em stdin/stdout. `sync` monta a posição oficial, `lift CASA` e `place CASA` movimentam uma peça, `raw HEX16` prepara a próxima leitura e `wait MS` avança o relógio. `interrupt` simula perda de aquisição. `help` lista os cenários aceitos por `new`. A entrada física reserva a ocupação exclusivamente à matriz.

## Diagnóstico de montagem

Requer Arduino CLI e core `esp32:esp32@3.3.12`; usa Wire do core. Instalar o core uma vez e compilar na raiz:

```powershell
arduino-cli core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli compile --fqbn esp32:esp32:esp32 --warnings all --build-path firmware/diagnostico/build firmware/diagnostico
arduino-cli upload --fqbn esp32:esp32:esp32 --port COM9 --build-path firmware/diagnostico/build firmware/diagnostico
arduino-cli monitor --port COM9 --config baudrate=115200
```

| Comando | Efeito |
| --- | --- |
| `m` | Última matriz válida (`X` ocupada, `.` vazia). |
| `r` | Reinicializa e verifica MCP23017. |
| `v` | Alterna COL_a LOW estática para medição; suspende varredura. |
| `o` | Consulta 0x3C e 0x3D e informa ACK ou ausência de resposta em cada endereço. |
| `s` | Toca o próximo dos onze efeitos no transdutor e imprime seu nome. |
| `t` / `?` | Em três etapas de 600 ms, combina verde com o som de lance, amarelo com o de conferência e vermelho com o de correção. A varredura continua. `?` mostra a ajuda. |

O diagnóstico usa o [mesmo driver MCP23017 da aplicação](../firmware/BoardHardware.h) e exibe leituras brutas. Em falha, o driver descarta o quadro e mantém o MCP em RESET. Use `r` para retomar. Para testar texto no OLED, grave a aplicação principal.

A sequência de medições e os critérios de aceitação estão no [guia de bancada](hardware.md#conferência-antes-de-fabricar-e-usar).
