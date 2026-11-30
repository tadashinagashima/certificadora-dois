# Tabuleiro de Xadrez Sensorial

Projeto de Engenharia de Computação da UTFPR, Câmpus Cornélio Procópio, para a Certificadora da Competência 2. O tabuleiro reconhece jogadas físicas a partir de 64 sensores magnéticos. O ESP32 combina as mudanças de ocupação com as regras da biblioteca THC, orienta os jogadores em dois OLEDs e envia a partida ao computador para registro em PGN.

![Os dois OLEDs durante uma partida, da vez das brancas à captura em D5](docs/preview/partida.gif)

[Ver os dois OLEDs com o áudio da apresentação · 16 segundos](docs/preview/sons-do-tabuleiro.mp4) · [Ouvir os efeitos e a bolha da captura](docs/firmware.md#ouvir-e-avaliar-os-efeitos)

A montagem de bancada utiliza três camadas de papelão sob o vidro, com a matriz suspensa e a eletrônica em protoboard. O gabinete de MDF está disponível como projeto de fabricação no FreeCAD. [Montagem e cuidados de manuseio](docs/hardware.md#mecânica-e-montagem)

## Jogar no protótipo

1. Confira a [pinagem da montagem](docs/hardware.md#indicadores-e-alto-falante) e conecte a DevKit V1 de 30 pinos por USB de dados. [Compile e grave o firmware](docs/firmware.md#compilar-e-gravar-o-esp32).
2. Feche o monitor serial e abra `python firmware/terminal.py --port COM9` com a porta da placa. O ambiente PlatformIO inclui pySerial. Em outro Python, instale `pyserial==3.5`.
3. O terminal abre na mesa atual. Uma placa recém-ligada inicia em **dois jogadores**, com os OLEDs a 400 kHz. A tecla **4** alterna entre dois jogadores e máquina de pretas. Use **2** para escolher uma lição ou **6** para editar os nomes. Monte as peças com A1 à esquerda das brancas. O LED verde indica prontidão.
4. No turno de um jogador, mova a peça e pressione **Enter**. No turno da máquina, execute o lance indicado nos OLEDs. O sistema registra a resposta automaticamente ao reconhecer o movimento completo e estável. Na promoção humana, **D, T, B ou C** escolhe a peça e confirma o lance. A tecla pode ser minúscula e pode ser pressionada durante a troca física. A máquina anuncia sua própria escolha.
5. Use `finish` para encerrar ou `resign white` / `resign black` para registrar abandono. Aguarde o caminho do PGN antes de desligar. Se a gravação falhar, mantenha a placa ligada e use `pasta CAMINHO` e `save`.

O PGN recebe automaticamente a data de início do computador, o local `UTFPR-CP`, a modalidade e os jogadores. Se uma pessoa e a máquina fizerem lances pelas pretas na mesma partida, ambas aparecem no registro.

A confirmação exige **500 ms de estabilidade**. Erguer e devolver uma peça à origem é um gesto silencioso. Se o destino de uma captura ficar incerto, os OLEDs pedem que a peça seja erguida e recolocada na casa final. Em caso de lance rejeitado, o jogador pode corrigir diretamente na mesa. [Orientações de jogo](docs/firmware.md#operar-pelo-terminal)

Em **Tutorial**, cada lição tem montagem própria, movimentos guiados e um fim. O roque exercita os dois lados do tabuleiro. A promoção pede uma torre. O en passant começa com o avanço duplo preto que cria a oportunidade de captura. Ao concluir, pressione 2 para escolher outra lição ou use `repetir`. Os tutoriais dispensam a gravação de arquivo. [Roteiro de apresentação com peças e lances](docs/firmware.md#roteiro-de-apresentação).

## Demonstração sem placa

Na raiz do repositório, com Python 3.9+, CMake 3.20+ e compilador C++14 (Visual Studio com ferramentas C++ no Windows):

```powershell
cmake -S firmware -B firmware/build
cmake --build firmware/build --config Release
python firmware/terminal.py --sim firmware/build/Release/tabuleiro_sim.exe
```

Em Linux/macOS com gerador de configuração única, use `python3 firmware/terminal.py --sim firmware/build/tabuleiro_sim`. A simulação usa a biblioteca padrão de Python. Dentro do terminal, digite uma linha de cada vez:

```text
sync
lift e2
place e4
confirm
finish
```

`confirm` equivale ao Enter em branco. O terminal informa o caminho de um novo arquivo em `build/partidas/`, com o corpo `1. e4 *`. Use `pgn` para consultar, `new` para começar outra partida e `sair` para fechar o terminal. A opção `--destino CAMINHO` escolhe outra pasta.

## Testes de regressão

A partir de um clone limpo, com CMake 3.20+, compilador com suporte a C++17 para os testes de periféricos e Python 3.10+, execute na raiz:

```powershell
cmake -S firmware -B firmware/build -DBUILD_TESTING=ON
cmake --build firmware/build --config Release
ctest --test-dir firmware/build -C Release --output-on-failure
```

A suíte usa o simulador, o leitor de teclas do terminal e substitutos locais de I²C e DMA. Exercita gestos, promoções, falhas na gravação do PGN, orientação dos OLEDs e reprodução sonora. As dependências dos testes acompanham o código ou a biblioteca padrão. Para compilar apenas o simulador C++14, use `-DBUILD_TESTING=OFF`.

## Guias do projeto

- [Arquitetura e requisitos](docs/arquitetura.md) descreve os cinco módulos de xadrez, a aplicação compartilhada e a divisão de responsabilidades entre placa e computador.
- [Firmware](docs/firmware.md) reúne os comandos, o protocolo, os cenários de simulação e o diagnóstico.
- [Hardware](docs/hardware.md) descreve a matriz de 64 reeds com pull-ups de 47 kΩ, os dois barramentos I²C, os projetos nativos e os ensaios de bancada.

O [procedimento de bancada](docs/hardware.md#conferência-antes-de-fabricar-e-usar) cobre acionamento dos reeds, capturas rápidas, recuperação dos OLEDs e medição da fluidez nas duas frequências.

## Equipe

Bruno Ferreira de Lima, Daniel Chien Chen Wang, Gustavo Yudi Yamada, Pedro Paulo da Silva Oliveira e Tadashi Bello Nagashima.

As fontes incluem a [licença do projeto](LICENSE), a [licença THC](firmware/xadrez/src/thc/LICENSE), a [licença dos símbolos KiCad](hardware/eletronica/LICENSE.KICAD) e os [créditos e licenças das amostras sonoras](firmware/samples/CREDITS.md).
