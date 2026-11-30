# Hardware

As fontes editáveis são o [projeto KiCad 10](../hardware/eletronica/tabuleiro-sensorial.kicad_pro) e o [modelo FreeCAD](../hardware/mecanica/tabuleiro_sensorial.FCStd). Manter folhas, biblioteca local e `sym-lib-table` juntos. Os esquemas têm três folhas: controle/alimentação, periféricos e matriz. A fonte da geometria é o FCStd paramétrico; editar no FreeCAD, sem regeneradores que sobrescrevam alterações manuais.

## Eletrônica adotada

A montagem usa uma DevKit V1 com ESP-WROOM-32, módulo CJMCU-2317 com MCP23017-E/SS, 64 reeds normalmente abertos, 64 diodos 1N4148 PTH, três LEDs, um alto-falante passivo e dois OLEDs I²C. O computador alimenta o protótipo, controla a partida por USB serial e recebe o PGN.

O pino **3V3/R15** alimenta a rede `3V3_IO`; GND é comum. **VIN/L15 fica desconectado.** Não usar fonte externa nem aplicar 5 V ao MCP, OLED ou sinais. Wi-Fi e Bluetooth não são necessários e não são inicializados pelo diagnóstico. O regulador marcado `1117C 33 D405` pertence à placa; sua capacidade útil será conferida no teste com o computador e cabo da demonstração.

Não duplicar passivos já existentes nos módulos. A BOM pode ser exportada do projeto KiCad conforme instruções ao final deste guia.

### Pinagem da DevKit V1

A1 usa identificadores **L1…L15 e R1…R15**, definidos neste projeto de cima para baixo: componentes voltados para o observador, antena em cima e USB embaixo. Não são números do módulo WROOM. A equipe confirmou EN/L1, VIN/L15, GPIO23/R1 e 3V3/R15. O [esquema original DOIT de 30 pinos, preservado em espelho](https://embedded-systems-design.github.io/overview-of-the-esp32-devkit-doit-v1/SchematicsforESP32.pdf), fundamenta a sequência; conferir a serigrafia ao conectar.

| Função | GPIO | Posição em A1 | Configuração |
| --- | --- | --- | --- |
| Wire · SDA / SCL do MCP | 21 / 22 | R5 / R2 | 100 kHz, pull-ups existentes a 3,3 V |
| Wire1 · SDA / SCL dos OLEDs | 32 / 33 | L6 / L7 | 100 ou 400 kHz, pull-ups integrados nos módulos |
| LEDs verde / amarelo / vermelho | 18 / 19 / 27 | R7 / R6 / L10 | Ativos HIGH, 100 Ω / 100 Ω / 1 kΩ |
| Alto-falante de headset | 25 | L8 | PWM digital por I²S/DMA, 330 Ω em série, retorno a GND |
| RESET MCP | 14 | L11 | Open-drain, pull-up externo de 10 kΩ |
| Alimentação dos periféricos | — | R15 | Saída 3V3 da placa |
| Terra | — | L14 / R14 | GND comum |

GPIO23/R1 e GPIO26/L9 estão disponíveis.

O esquema KiCad identifica a rede digital do transdutor como `SPEAKER_PWM`. O modelo mecânico identifica as ligações dos indicadores e da cápsula na propriedade `Ligacao`.

A UART0 atende a comunicação pelo conversor USB da DevKit. A referência no firmware está em [board_config.h](../firmware/board_config.h).

### MCP23017 e matriz direta

U1 representa o **CI SSOP28**, não a ordem dos headers do CJMCU-2317. Conferir VCC, GND, SDA, SCL, RESET, A0–A2 e portas por serigrafia/continuidade. Alimentar em 3,3 V; A0/A1/A2 em GND definem `0x20`. Verificar os pull-ups I²C já presentes e sua ligação a 3,3 V; R1/R2 de 4,7 kΩ representam a necessidade elétrica, não resistores extras obrigatórios. C4 de 100 nF fica próximo ao MCP, se não houver desacoplamento equivalente no módulo.

| Barramento | Porta MCP | Pino do CI |
| --- | --- | --- |
| COL_a…COL_f | GPA0…GPA5 | 21…26 |
| COL_g / COL_h | GPA7 / GPB7 | 28 / 8 |
| ROW_1…ROW_7 | GPB0…GPB6 | 1…7 |
| ROW_8 | GPA6 | 27 |

Cada casa conecta `ROW → anodo 1N4148 → catodo → reed → COL`. A faixa do diodo aponta para o reed/coluna. SW1/D1=a1, SW8/D8=h1, SW57/D57=a8 e SW64/D64=h8.

**R16…R23 são oito pull-ups de 47 kΩ**, um entre cada ROW e 3V3_IO; a equipe confirmou seu estoque. As linhas chegam diretamente ao MCP e ficam LOW quando a casa da coluna selecionada está ocupada. Não adicionar pull-ups de 10 kΩ em paralelo.

A varredura mantém `OLATA=OLATB=0`, libera a coluna anterior e seleciona uma única saída LOW. Nas colunas liberadas, o driver de saída fica desligado e o pull-up interno mantém o pino em HIGH. A aplicação e o diagnóstico configuram `GPPUA=0xBF` e `GPPUB=0x80` após cada reset. As oito linhas dos reeds continuam usando apenas os resistores externos de 47 kΩ. O firmware aguarda **300 µs** antes de ler GPIOA e GPIOB. Os dois bytes contêm também os bits das colunas, embora só os bits das linhas determinem a ocupação. GPA7 e GPB7 servem exclusivamente para selecionar colunas. [Datasheet MCP23017, revisão D](https://ww1.microchip.com/downloads/aemDocuments/documents/APID/ProductDocuments/DataSheets/MCP23017-Data-Sheet-DS20001952.pdf)

### Periféricos

#### OLEDs de 0,96"

Os módulos de 128×64 foram anunciados como SSD1315 (`NFP1315-157BY`). O firmware usa a inicialização SSD1315 NONAME da U8g2 2.36.18. Confira o controlador e a resolução do lote pela legibilidade do quadro inteiro. [Perfil da U8g2](https://github.com/olikraus/u8g2/wiki/u8x8setupcpp) · [Datasheet SSD1315](https://files.waveshare.com/upload/f/f0/SSD1315_1.1.pdf)

| Vista de quem joga | Referência no esquema | Endereço de 7 bits | Marcação no módulo |
| --- | --- | --- | --- |
| Esquerda | J2 | 0x3D | 0x7A, R12 |
| Direita | J3 | 0x3C | 0x78, R11 |

| Pino lógico de J2 e J3 | Rede | DevKit V1 |
| --- | --- | --- |
| 1 · GND | GND | L14 ou R14 |
| 2 · VCC | 3V3_IO | R15 |
| 3 · SCL | OLED_SCL | GPIO33/L7 |
| 4 · SDA | OLED_SDA | GPIO32/L6 |

Confira a serigrafia antes de ligar os conectores. Os módulos ficam lado a lado, em paralelo em **Wire1**. Cada módulo traz 4,7 kΩ para 3,3 V em SDA e em SCL. Com ambos conectados, cada linha tem aproximadamente 2,35 kΩ. A montagem usa esses resistores integrados e os capacitores já instalados. O MCP23017 permanece em **Wire**, endereço 0x20, com as redes I2C_SDA e I2C_SCL e os pull-ups existentes.

Ao ligar, Wire opera a 100 kHz no MCP23017 e Wire1 a 400 kHz nos dois OLEDs. Aplicação e diagnóstico usam esses valores. No terminal da partida, `oled 100` reduz a velocidade dos OLEDs e `oled 400` restaura o padrão. A mudança ajusta o relógio de Wire1 durante a partida e preserva o quadro em envio. `tecnico` informa a frequência, os dois endereços e o estado de cada módulo. Uma falha de comunicação em Wire1 permite continuar a varredura da matriz em Wire.

Os dois OLEDs responderam nas duas velocidades com as 32 peças paradas após a troca do fio de SCL. Em duas coletas posteriores com a mesa vazia, o firmware completou 15,5–16,0 pares de quadros/s a 100 kHz e 19,9–20,0 a 400 kHz, em janelas de cerca de 11 s com e sem efeitos sonoros. Ambas registraram zero falhas de varredura e de áudio. Na montagem, a equipe observou animações mais fluidas a 400 kHz, com a mesma qualidade sonora nas duas velocidades.

#### Indicadores e alto-falante

Cada GPIO alimenta o ânodo do LED pelo respectivo resistor. O cátodo vai ao GND comum. Verde (D65/R7) indica mesa pronta ou PGN salvo, amarelo (D66/R8) indica estabilização, conferência, promoção ou gravação pendente, e vermelho (D67/R9) indica montagem, falha ou correção.

| LED | Resistor | Tensão no resistor | Tensão no LED | Corrente |
| --- | ---: | ---: | ---: | ---: |
| Verde / amarelo, reaproveitados | 100 Ω | 0,932 V | ≈ 2,1 V | 9,32 mA |
| Vermelho | 1 kΩ | 1,42 V | 1,84 V | 1,42 mA |

As medidas da montagem dão luminosidades visualmente semelhantes nos três indicadores.

#### Áudio no circuito montado

A ligação montada é **GPIO25/L8 → R10 de 330 Ω → LS1 de 32,6 Ω → GND**. Os resistores dos LEDs são 100 Ω no verde (GPIO18/R7), 100 Ω no amarelo (GPIO19/R6) e 1 kΩ no vermelho (GPIO27/L10). Os dois barramentos I²C conservam a pinagem. A versão de apresentação usa apenas estes componentes.

O ESP32 modula a largura dos pulsos na saída digital GPIO25 a 96 kHz nominais. Nas pausas, o duty é zero. Ao fim de um efeito, o firmware drena zeros, comuta o pino para a saída digital LOW e para o transmissor. Em caso de falha, a comutação para LOW precede a recuperação. Durante o efeito, o circuito de uma só saída apresenta componente contínua. A polarização foi incorporada à gravação e decai até zero ao fim de cada efeito.

Usando 3,3 V ideais e a resistência contínua da bobina, a corrente de pulso calculada é **9,1 mA**. Para duty médio `D` entre 0 e 1, o modelo resistivo dá corrente média de `9,1 × D` mA e RMS de `9,1 × √D` mA. As potências médias estimadas são `27,3 × D` mW no resistor e `2,70 × D` mW na bobina. Na sequência da demonstração, a maior média móvel de duty em 100 ms foi de 48,2%, equivalente a cerca de 13,2 mW e 1,30 mW, respectivamente. Esses valores são cálculos para a sequência reproduzida. A impedância em alta frequência, a saída real do GPIO e a resposta mecânica do headset afetam a corrente, a temperatura e o som.

Sem filtro externo, a tensão no pino continua pulsada. A portadora e suas bandas laterais chegam à carga. O headset atenua parte da energia fora da faixa audível, com resposta dependente da montagem. O vídeo e os arquivos de escuta representam a banda de áudio. Para medir no protótipo, referencie ambas as pontas do osciloscópio ao GND da placa e meça cada lado de R10. A diferença dividida por 330 Ω fornece a corrente instantânea. Confira a largura dos pulsos durante o som e o nível LOW em repouso. [Ensaio de áudio, aquisição e telas](firmware.md#avaliação-no-protótipo)

**Ensaio opcional de volume.** R10 montado é de 330 Ω. Para ensaiar 220 Ω, desligue o USB, substitua somente R10 e mantenha a cápsula na mesma posição. Com 3,3 V ideais e 32,6 Ω na bobina, a corrente de pulso calculada passa de 9,1 para 13,1 mA. Isso equivale a +3,1 dB na tensão sobre a bobina para a mesma gravação. Compare à distância de jogo, no mesmo ambiente. Se medir a corrente, divida a queda em R10 pelo valor instalado. A ficha da Espressif especifica a corrente de saída sob condições de tensão e força de acionamento. A resposta acústica e a potência nominal da cápsula reaproveitada precisam ser verificadas na montagem. [Características elétricas do ESP32-WROOM-32, seção 5.3](https://documentation.espressif.com/esp32-wroom-32_datasheet_en.pdf)

## Mecânica e montagem

O protótipo de bancada usa o vidro de jogo sobre três camadas de papelão cortadas sob medida e coladas com cola quente. Os reeds atravessam o suporte. Sob o papelão, a fiação da matriz fica suspensa, com condutores e junções sem isolamento. Jumpers conectam a matriz à protoboard com a DevKit, o expansor e os resistores. O conjunto permanece imóvel durante o jogo. Os ímãs foram fixados com cola quente na face externa das bases. O disco saliente reduz a superfície de apoio e as peças podem tombar ao toque. O encaixe rebaixado para deixar o ímã nivelado com a base é parte do projeto planejado.

Antes de deslocar o conjunto, desligue o USB. Depois do deslocamento, inspecione as junções sob o papelão e confira com multímetro a continuidade das redes e possíveis contatos entre redes independentes antes de religar. A estabilidade observada em repouso não verifica o isolamento durante o transporte.

### Gabinete de MDF previsto no FreeCAD

As dimensões e a lista de corte abaixo se referem ao gabinete projetado para uma futura montagem. A caixa de MDF não foi fabricada.

A planilha `Parametros`, coluna B, controla o modelo; preservar aliases e fórmulas ao recomputar. Usa operações nativas de Part, sem complementos. Os valores abaixo são os parâmetros do gabinete planejado, sujeitos às medidas reais antes de fabricar:

| Parâmetro / elemento | Valor |
| --- | --- |
| `Outer` / `Game` / `Pitch` / `Margin` | 350 / 300 / 37,5 / 25 mm |
| Vidro removível (`GlassNominal` / `Glass`) | 350 × 350 × 3 mm; medir o vidro disponível |
| Altura / pés | 60 / 3 mm |
| MDF fundo / paredes / suporte | 6 / 9 / 6 mm |
| Junta (`Gasket` / `GasketWidth`) | 1 mm comprimida / 10 mm de largura |
| Reed vertical (`ReedDiameter` / `ReedLength`) | Envelope Ø2 × 14 mm |
| Furo / folga ao vidro (`ReedHole` / `SensorGap`) | Ø2,8 mm / 3 mm do topo do corpo |
| Terminais acima / abaixo | 1,5 / 5 mm retos ilustrativos |
| Canais de fios | 3 mm de largura × 2 mm de profundidade |
| Ímã de referência | Ferrite Ø12 × 3 mm |
| Apoios / passagem de parafuso / piloto | 12 × 12 mm / Ø3,4 mm / Ø2,5 mm |
| LEDs | Três furos Ø5 mm na frente, com o amarelo ao centro |

A frente (brancas) fica no menor Y. Centros: `X=Margin+(coluna+0,5)×Pitch`, `Y=Margin+(linha+0,5)×Pitch`; a1=(43,75;43,75), h8=(306,25;306,25) mm. Não espelhar casas ao montar pela face inferior.

O fundo ocupa Z=0…6; suporte Z=50…56; junta Z=56…57; vidro Z=57…60. O reed ocupa Z=40…54, centro Z=47: 10 mm abaixo da face inferior do vidro. O ímã ilustrado ocupa Z=60,2…63,2; seu centro fica 14,7 mm acima do centro do reed. Essas cotas não representam alcance magnético validado; feltro e embutimento mudam a distância real.

Fundo e suporte medem 350×350×6 mm, com quatro escareados de 90°, Ø6,8×1,7 mm para furos Ø3,4. Paredes frontal/traseira: 350×44×9 mm; laterais: 332×44×9 mm. Travessa central: 332×12×9 mm entre d/e. Apoios de canto possuem pilotos de 10 mm; selecionar fixação e comprimento dos parafusos conforme o MDF.

O suporte tem 64 furos, canais, coletores e passagem de chicote 8×28 mm. Vidro apoiado em junta periférica externa 346×346 mm, com duas pegas laterais R10. A frente recebe verde, amarelo e vermelho nessa ordem, com centros nominais em X = 115, 175 e 235 mm. A abertura lateral de 70×20 mm dá acesso ao USB. Conferir bordas lapidadas, apoio, remoção e retenção no transporte. Fios, soldas, cruzamentos e terminais dobrados não estão modelados; manter redes distintas isoladas e abaixo do apoio do vidro.

Reservas `REF` são envelopes, não desenhos de fabricante: ESP32/USB 58×30×15 mm, placa MCP/interfaces 85×65×18 mm. Há 7 mm nominais entre a placa e os terminais inferiores dos reeds, sem fios/conectores. Medir módulos, USB e furação antes de fabricar suportes. Para a demonstração, posicionar os dois OLEDs lado a lado fora da caixa, com os cabos acessíveis. O modelo mecânico usa montagem externa para as telas. O grupo Interface registra também o transdutor e sua ligação. A posição e o diâmetro da cápsula dependem da montagem e não definem furação no MDF.

## Editar, exportar e conferir

KiCad: editar as folhas nativas, manter a biblioteca `Sensory.kicad_sym` e executar na raiz (PowerShell, Python 3 e KiCad CLI 10):

```powershell
python hardware/eletronica/exportar.py --kicad-cli 'C:\Program Files\KiCad\10.0\bin\kicad-cli.exe'
```

Executa ERC, confere alimentação, matriz e pinagem contra `board_config.h`; exporta PDF, BOM CSV e netlist XML em `hardware/eletronica/build/`. Não modifica o esquema. Os símbolos locais seguem [LICENSE.KICAD](../hardware/eletronica/LICENSE.KICAD), com a exceção upstream para projetos eletrônicos.

FreeCAD: editar a planilha e as operações, recomputar e salvar o FCStd. Para conferir sólidos/coordenadas, exportar STEP e lista de corte a partir do documento atual (FreeCAD 1.1+):

```powershell
& 'C:\Program Files\FreeCAD 1.1\bin\python.exe' hardware/mecanica/exportar.py
```

A exportação não salva nem substitui o FCStd; os resultados ficam em `hardware/mecanica/build/`. STEP não conserva a planilha/expressões. Para imagens ou pranchas adicionais, usar a exportação do editor quando necessária. Alterações de dimensões/pinagem exigem revisar a documentação, `board_config.h` e as verificações correspondentes. O exportador FreeCAD confere sólidos, colisões e orientação das 64 casas. A lista de corte usa as dimensões externas dos sólidos atuais; furos, recortes e materiais devem ser conferidos no modelo antes de fabricar.

## Conferência antes de fabricar e usar

1. Sem energia, verificar continuidade, curtos, faixa dos diodos, terras, pinagem real dos módulos e pull-ups I²C existentes.
2. Na matriz já soldada, testar o acionamento com as bases reais e o vidro na altura prevista. Cada peça deve acionar só sua casa e liberar ao ser retirada, inclusive perto das fronteiras e com vizinhos.
3. Com os 47 kΩ, usar `v` do diagnóstico para medir VDD, coluna e ROW com zero, um e oito contatos fechados. Exigir ROW ocupada <0,2×VDD e vazia >0,8×VDD (0,66/2,64 V a 3,3 V), com margem. Não usar média da varredura no multímetro como nível LOW.
4. Retomar a varredura e testar todas as casas, cantos, colunas g/h, posição inicial e retângulos de três/quatro contatos. Não devem existir casas fantasma ou instabilidade. Conferir acomodação dos 300 µs com a fiação real.
5. Com o USB e cabo da demonstração, medir o 3V3 na placa e nos módulos durante varredura, atualização do OLED e teste `t`. Conferir 3,0…3,6 V, aquecimento e ausência de resets ou desconexões.
6. Em `o` do diagnóstico, conferir ACK à esquerda em 0x3D e à direita em 0x3C. Na aplicação, abrir `tecnico` e executar o roteiro de roque nas duas velocidades (`oled 100` e `oled 400`). Observar se o sprite atravessa a emenda na direção correta, se todas as oito páginas são desenhadas e se algum pedaço da cena anterior persiste. Conferir estabilidade e ausência de falsos movimentos durante vários ciclos.
7. Se houver analisador lógico, medir SDA/SCL nos dois pares durante a animação. Conferir frequência, subida, ACK e intervalos entre varreduras. Para estimar FPS reais com carga, filmar a animação com taxa conhecida e contar quadros distintos no intervalo. Usar 400 kHz na apresentação se os módulos e o chicote sustentarem a comunicação. Registrar em bancada a frequência e a fluidez obtidas.
8. Desligar para montar com apenas um OLED e repetir a jogada. Repetir com o outro. Confirmar que a tela presente e o registro USB funcionam. Para exercitar a recuperação em operação, isolar temporariamente SDA de **um** painel com uma chave preparada sem energia, mantendo alimentação e terra. Após reconectar, esperar a sondagem e conferir a repintura completa. Verificar também a correção direta de um lance, a reposição após perda de aquisição, o PGN no computador, isolamento e acesso ao fundo/USB.

Para medir rejeições em uso, jogue pelo menos 20 capturas legais numa sequência anotada, alternando a ordem de retirada e o ritmo habitual dos jogadores. Conte separadamente as aceitas no primeiro Enter, as que pediram apenas conferir o destino e as que exigiram reposição integral. Inclua arraste sobre uma casa vizinha, peça derrubada e recuperada, captura com retirada rápida e correção direta de um pouso incorreto. Compare o SAN salvo com cada jogada executada. Qualquer lance diferente do executado deve ser investigado. Registre a frequência de Wire1 e repita nas duas velocidades para comparar com a experiência no firmware `6749edf`.
