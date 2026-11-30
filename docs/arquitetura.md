# Arquitetura e requisitos

Cada uma das 64 casas informa um bit de ocupação. Para identificar qual peça se moveu, o firmware relaciona a sequência de casas liberadas e ocupadas com a posição oficial e os lances legais da vez. O registro em PGN contém apenas os movimentos aceitos.

## Organização

O ESP32 comunica-se com a matriz e os OLEDs por barramentos I²C independentes. [Pinagem da DevKit](hardware.md#pinagem-da-devkit-v1)

```mermaid
flowchart LR
    M[Matriz de reeds] <--> X[MCP23017]
    X <-->|Wire 21/22| E[ESP32]
    PC[Terminal no computador] <-->|USB serial| E
    PC --> PGN[Arquivo PGN]
    E -.->|18 / 19 / 27| S[LEDs verde, amarelo e vermelho]
    E -->|PWM GPIO25 e 220 Ω| A[Alto-falante passivo]
    E -.->|Wire1 32/33| O[OLED esquerdo 0x3D e direito 0x3C]
```

A montagem adota USB do computador, regulador da DevKit V1, matriz direta e oito pull-ups de 47 kΩ. Conexões e parâmetros estão em [hardware.md](hardware.md).

| Componente | Responsabilidade |
| --- | --- |
| `Hardware` / aquisição | Varrer o MCP23017, publicar quadros completos e informar falhas. |
| `MoveTracker` | Preservar alterações de ocupação e confiabilidade da tentativa. |
| `ChessAdapter` | Manter posição, regras legais e SAN, usando THC local. |
| `MoveInterpreter` | Relacionar snapshot da tentativa e posição oficial sem modificar nenhum deles. |
| `GameController` | Coordenar observação, confirmação, promoção, retomada e encerramento. |
| `GameRecord` | Registrar lances aceitos e produzir PGN consistente com os contextos recebidos. |
| `BoardApp` | Filtrar sensores, atualizar sinais e coordenar Controle/Registro. |
| `terminal.py` | Operar a partida, conferir o PGN recebido e publicá-lo no computador. |
| `ArcadeDisplay` / `Display` | Compor as duas imagens do jogo e enviar os buffers aos OLEDs em Wire1. |
| `GameAudio` / `ArcadeSound` | Selecionar o efeito pelo estado e pelo instante da animação. A tarefa de áudio lê as gravações em flash e envia as larguras de pulso por I²S/DMA em GPIO25. O diagnóstico compartilha esse reprodutor. |
| `SerialGame` | Atender ao protocolo da partida. As posições de ensaio, a ocupação injetada e o relógio virtual pertencem à compilação nativa. |
| `main.cpp` / simulador | Adaptar GPIO e Serial ou ocupações simuladas e stdin/stdout à mesma aplicação. |

O firmware da partida e o diagnóstico usam o mesmo [driver da matriz](../firmware/BoardHardware.h). O simulador substitui os contatos por leituras com relógio virtual e usa o mesmo filtro e o mesmo protocolo da placa.

A cada mudança qualificada, o interpretador compara a ocupação final com a de todos os lances legais gerados pela THC. Num roque são quatro casas alteradas. Numa captura comum, o destino já estava ocupado, por isso a saída e o pouso ajudam a identificar a vítima. Se o jogador precisar esclarecer o destino, o controle conserva a posição e pede um gesto local. Ao completar o gesto solicitado, a aplicação reavalia a confirmação pendente. Uma rejeição por lance ilegal permite corrigir diretamente a mesa e confirmar a nova tentativa. O Enter guarda as alterações de ocupação da tentativa. Recolocar a peça de origem, mesmo ao levantar outra na mesma varredura, cancela essa autorização. Uma descontinuidade da aquisição descarta a evidência intermediária, a autorização e a seleção da promoção. Uma interrupção persistente exige reencontrar a posição oficial.

As três modalidades compartilham o interpretador e o registro. O jogador autoriza seu gesto por Enter ou, na promoção, pela tecla da peça. Na vez da máquina, a THC escolhe a resposta das pretas. A própria aplicação a confirma após reconhecer sua execução física e a estabilidade final. Os tutoriais fornecem uma FEN e uma sequência de movimentos físicos. O interpretador considera a sugestão ao reconhecer gestos parciais e exige a chegada física compatível e a evidência de captura. O controle aplica o lance numa cópia da posição e o registro confere o SAN, a posição resultante e o resultado antes de publicar a jogada.

O computador confirma a gravação somente depois de verificar e publicar o PGN. Enquanto aguarda essa confirmação, o ESP32 conserva a partida encerrada em RAM. O [guia de firmware](firmware.md) descreve a recuperação e os comandos. O [modelo Astah](diagramas/tabuleiro-xadrez-sensorial.asta) contém os diagramas editáveis de atividades e componentes, incluindo a escolha antecipada de promoção, a conferência do destino de captura e a gravação por USB. No fluxo de atividades, a espera conserva a tentativa enquanto chegam as leituras necessárias para decidir.

## Requisitos funcionais

| ID | Comportamento verificável |
| --- | --- |
| RF01 | Cada reed indica a ocupação de sua casa. |
| RF02 | Duas leituras consecutivas iguais qualificam cada mudança por casa. A aceitação exige 500 ms de estabilidade do quadro filtrado. Uma vacância isolada num destino concorrente pode exigir conferência da captura. |
| RF03 | Um Enter solicita a confirmação e permanece válido durante a estabilização, a conclusão e a conferência local da captura. |
| Modo máquina | A tecla 4 alterna a modalidade da partida. O terminal e os OLEDs indicam o lance das pretas. O controle registra automaticamente a resposta física correta e estável. |
| Tutorial | Selecionar e reiniciar roque, promoção ou en passant. Os OLEDs orientam a montagem e o gesto. O último passo libera outra lição ou a repetição, sem arquivo PGN. |
| RF04 | A confirmação exige um candidato identificável na posição oficial. Um destino de captura indistinguível pode ser esclarecido levantando e recolocando a peça. |
| RF05 | A validação cobre capturas, roque, en passant e promoção. |
| RF06 | Apenas lances confirmados e legais atualizam a posição. |
| RF07 | Os OLEDs mostram o gesto e as casas a corrigir. LEDs e motivos sonoros distinguem prontidão, conferência e erro. O terminal permite continuar com as telas indisponíveis. |
| RF08 | O pouso qualificado na última fileira abre a escolha enquanto decorrem os 500 ms. A peça escolhida por D/T/B/C ou pela THC permanece selecionada durante a troca no destino. O registro exige posição estável e legal. |
| RF09 | O terminal permite encerrar a partida ou registrar abandono. |
| RF10 | Mate, afogamento e material insuficiente reconhecido pela THC encerram a partida. |
| RF11 | O PGN contém os lances aceitos em SAN, o resultado, o local, a data de início e os participantes de cada lado, inclusive quando a máquina e uma pessoa dividem as pretas. |
| RF12 | O terminal salva o PGN das partidas convencionais automaticamente em arquivo novo e permite repetir uma gravação pendente. |
| RF13 | Os dois OLEDs coordenam vez, lances, tutoriais, reposição e encerramento. A aquisição e o PGN funcionam com um painel ausente. |

## Requisitos não funcionais

| ID | Critério |
| --- | --- |
| RNF01 | Uma peça aciona apenas a casa correspondente nas condições de montagem ensaiadas. |
| RNF02 | Aquisição, interpretação, regras, controle, interface e registro têm responsabilidades identificáveis e podem ser verificados separadamente. |
| RNF03 | Alimentação e sinais respeitam os limites dos componentes. A validação elétrica exige medição na montagem. |
