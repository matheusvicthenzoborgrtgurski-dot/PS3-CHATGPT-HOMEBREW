# PS3 CHATGPT — Fase 1

Homebrew nativo para PlayStation 3 escrito em **C** com **PSL1GHT**, empacotado como
PKG instalável. A aplicação abre com a tela de créditos, entra no menu principal e
oferece a tela de conversa com campo de mensagem, histórico, sugestões e suporte a
teclado USB — tudo desenhado direto no framebuffer XRGB, com a fonte **Inter**
renderizada por FreeType (antialiasing).

A fase continua **offline**: não há rede, não há API de IA, não há credenciais.
O histórico e a digitação são locais; a ponte com um serviço de IA fica para a
próxima etapa.

![Tela de conversa](docs/preview-chat.png)

![Menu principal](docs/preview-menu.png)

![Cartões de sugestões](docs/preview-suggestions.png)

> As imagens acima são geradas compilando `source/main.c` no PC com o framebuffer
> simulado de `tools/preview/` (1280x720) e a mesma fonte Inter. Elas mostram o que
> o código desenha, mas **não** são capturas de um PS3 real.

## O que esta fase entrega

- **Menu principal** com Novo Chat, Histórico, Sugestões e Configurações, com
  destaque do item selecionado (fundo, barra de acento e contorno roxo).
- **Tela de conversa**: histórico com balões alinhados por autor, rolagem,
  campo de mensagem com cursor piscando, contador `n/512` e botão Enviar.
- **Teclado USB real** via `ioKbInit`/`ioKbRead` (libio, `io/kb.h`): letras,
  números, espaço, acentos (Latin-1 → UTF-8), backspace, Enter, Shift+Enter,
  setas, Page Up/Down e Esc.
- **Limite de 512 caracteres** contado em caracteres (não em bytes), com o
  contador mudando de cor ao chegar no limite.
- **Saída somente pelo Círculo**: segurar o Círculo por **5 segundos** encerra o
  aplicativo, com anel de progresso e porcentagem de 0% a 100% no cabeçalho.
  Soltar antes de 5 s apenas volta para a tela anterior (quando há uma).
  **START não encerra mais** o aplicativo.
- **Desempenho**: a tela só é redesenhada quando algo muda (entrada, seleção,
  piscada do cursor, progresso do Círculo). Parado, o aplicativo não desenha e
  não fica girando no vsync.
- Encerramento seguro de FreeType, teclado, controle e framebuffer.

## Controles

| Ação | Controle | Teclado |
| --- | --- | --- |
| Selecionar / enviar | Cruz (X) | Enter |
| Voltar | Círculo (O) curto | Esc |
| **Sair do aplicativo** | **segurar Círculo por 5 s** | — |
| Limpar mensagem | Quadrado | — |
| Sugestões | Triângulo | — |
| Rolar histórico | L1 / R1 (linha), L2 / R2 (página) | setas, Page Up/Down |
| Nova linha na mensagem | — | Shift+Enter |

O botão START é ignorado de propósito: a única saída pelo controle é o Círculo
segurado. Sair pelo XMB continua funcionando pelo callback do `sysutil`.

## Teclado USB: o que é real e o que depende do sistema

A leitura usa a API de teclado do PSL1GHT (`libio`, `io/kb.h`), a mesma que o
firmware expõe para homebrew:

```c
ioKbInit(MAX_KB_PORT_NUM);
ioKbSetReadMode(port, KB_RMODE_INPUTCHAR);
ioKbSetCodeType(port, KB_CODETYPE_ASCII);
ioKbGetInfo(&info);           /* teclado conectado? */
ioKbRead(port, &data);        /* caracteres pendentes desde a última leitura */
```

Consequências práticas, que valem registrar com honestidade:

- O **layout e o Shift são aplicados pelo sistema** (modo `INPUTCHAR` + `ASCII`),
  então o teclado segue o mapeamento configurado no PS3.
- Teclas sem representação ASCII chegam marcadas com `KB_RAWDAT` e são
  traduzidas para navegação, backspace, Enter e Esc.
- Valores acima de `0x7E` são tratados como **Latin-1** e convertidos para UTF-8,
  o que cobre acentos em layouts que devolvem caracteres acentuados. Se o layout
  do console devolver apenas ASCII, os acentos precisam de tecla morta/combinação
  do próprio teclado.
- Sem teclado conectado, `input_keyboard_connected()` retorna 0, o rodapé mostra
  `TECLADO USB AUSENTE` e **nenhum caractere é inventado**.

**Não testado em hardware:** a leitura real do teclado no PS3 precisa ser
confirmada no console. O que foi verificado está listado no fim deste documento.

## Desempenho

O laço principal (em `source/main.c`) só desenha e faz flip quando há mudança:

| Situação | Antes (Fase 0) | Agora |
| --- | --- | --- |
| Parado na tela | redesenho e flip em todo quadro | nenhum desenho (2,5 quadros/s só da piscada do cursor) |
| Digitando | — | um desenho por evento de entrada |
| Fundo | laço por pixel com divisão | cor calculada uma vez por linha |

Medição feita no PC com o harness de `tools/preview/` (`PREVIEW_SECONDS`), que
conta os flips realmente apresentados em 5 s: **13 apresentações (~2,5/s)** na
versão atual contra **8731 (~1746/s)** no commit anterior — o harness de PC não
tem vsync, então no PS3 o número antigo ficava limitado a 60/s. É uma medida de
cadência de desenho, não de tempo de CPU no console.

Marcadores como a porcentagem do Círculo são atualizados pelo relógio do sistema
(`sysGetSystemTime`), sem bloquear a leitura do controle: o laço dorme 8 ms
quando não há nada a fazer.

## Diagnóstico de inicialização

Cada etapa da inicialização imprime uma linha no `stdout` (visível pela saída do
HEN/TTY), antes e depois da chamada:

```
PS3 CHATGPT: boot: fb_init
PS3 CHATGPT: fb_init rc=0 (1280x720)
PS3 CHATGPT: boot: framebuffer ready
PS3 CHATGPT: freetype rc=0 (Inter loaded)
PS3 CHATGPT: boot: layout ready
PS3 CHATGPT: boot: state ready
PS3 CHATGPT: sysutil callback rc=0 (slot=0)
input: ioPadInit -> ok
PS3 CHATGPT: boot: pad ready
PS3 CHATGPT: boot: first frame presented
input: ioKbInit -> ok (rc=0x00000000)
input: keyboard ready (0 attached)
PS3 CHATGPT: boot: keyboard step complete
```

O teclado é inicializado **depois** do primeiro quadro já estar na tela: sem
teclado (ou com falha na biblioteca) o aplicativo continua funcionando pelo
controle, e o rodapé mostra `TECLADO USB AUSENTE`.

A memória da interface fica em `.bss`/estática, não na pilha. Medição com
`-fstack-usage` do `ppu-gcc`: quadro de `main()` de **384 bytes** na Fase 0,
**147 008 bytes** na primeira versão da Fase 1 (acima da pilha padrão do processo,
o que derrubava o aplicativo na abertura) e **560 bytes** agora.

## Toolchain fixado

A compilação usa **exatamente** o release pré-compilado do SDK oficial:

| Item | Valor |
| --- | --- |
| Release | [`ps3dev/ps3dev` `nightly-2026-11-16`](https://github.com/ps3dev/ps3dev/releases/tag/nightly-2026-11-16) |
| Asset | `ps3dev-linux-X64.tar.gz` |
| SHA-256 | `1d4a518cd0afc05dd75246d71ca016d8f8aa918ba3ec452ba92b865137afe054` |
| Conteúdo | ps3toolchain + PSL1GHT + ps3libraries pré-compilados |
| PSL1GHT | `dd4e8c9be744e3273d665c393fa6d97a87402e2e` (ver `ps3dev/build.txt`) |
| ps3libraries | `f671e1158e5db2520c172bd600d55d9fce3d15d0` |
| Compilador | `ppu-gcc` 13.2.0 |

## Como compilar

```bash
# 1. baixe e extraia o SDK fixado
curl -fL -o ps3dev.tar.gz \
  https://github.com/ps3dev/ps3dev/releases/download/nightly-2026-11-16/ps3dev-linux-X64.tar.gz
echo "1d4a518cd0afc05dd75246d71ca016d8f8aa918ba3ec452ba92b865137afe054  ps3dev.tar.gz" | sha256sum -c -
mkdir -p "$HOME/ps3sdk" && tar xzf ps3dev.tar.gz -C "$HOME/ps3sdk"

# 2. aponte o ambiente para o SDK
export PS3DEV="$HOME/ps3sdk/ps3dev"
export PSL1GHT="$PS3DEV"

# 3. compile e empacote
make          # PS3-CHATGPT-TEST.pkg + PS3-CHATGPT-TEST.gnpdrm.pkg
make dist     # também copia os entregáveis para dist/
```

Saídas:

| Arquivo | Uso |
| --- | --- |
| `dist/PS3-CHATGPT-TEST.pkg` | pacote NPDRM finalizado — **use este no PS3 com HEN** |
| `dist/PS3-CHATGPT-TEST-debug.pkg` | pacote não finalizado (revisão `0x0000`), para inspeção/depuração |
| `dist/SHA256SUMS.txt` | hashes dos pacotes |

Identidade do pacote: `TITLE_ID = CHATGPT01`,
`CONTENT_ID = UP0001-CHATGPT01_00-0000000000000000`,
título no XMB `PS3 CHATGPT - Fase 1`.

## Preview no PC (opcional)

O harness de `tools/preview/` substitui o framebuffer por dois buffers na memória
e escreve um PPM. Para ver a tela com a fonte Inter é preciso um FreeType de host:

```bash
gcc -O1 -Wall -Wextra -std=gnu99 -DPREVIEW_FREETYPE \
    -Itools/preview -Isource -I/usr/include/freetype2 \
    source/main.c source/input.c \
    tools/preview/fb_stub.c tools/preview/fb_freetype_host.c \
    -lfreetype -lm -o /tmp/preview

PS3CHAT_PREVIEW=chat PREVIEW_OUT=/tmp /tmp/preview       # menu, chat, suggestions, settings ou credits
PREVIEW_SECONDS=5 /tmp/preview                            # mede quadros apresentados
```

Sem `-DPREVIEW_FREETYPE` o preview usa o fallback bitmap embutido, o mesmo que o
PS3 usa quando o arquivo da fonte não pode ser carregado.

## Integração contínua

`.github/workflows/build.yml` roda em `ubuntu-24.04`, baixa o SDK fixado, confere
o SHA-256, compila com `make dist` e publica o artefato **`PS3-CHATGPT-TEST`**
com `PS3-CHATGPT-TEST.pkg`, `PS3-CHATGPT-TEST-debug.pkg` e `SHA256SUMS.txt`.

## Instalar no PS3 (HFW 4.93 + HEN)

1. Ligue o console com HFW 4.93 e ative o **HEN** (ícone *Enable HEN* no XMB).
2. Copie `PS3-CHATGPT-TEST.pkg` para a raiz de um pendrive FAT32, ou para
   `/dev_hdd0/packages/` via FTP.
3. Abra **Package Manager → Install Package Files → Standard** e instale o PKG.
4. O ícone *PS3 CHATGPT - Fase 1* aparece na coluna **Game**; inicie por ele.
5. Para sair, **segure o Círculo por 5 segundos** (ou saia pelo XMB).

## Estrutura

```
Makefile                     build + empacotamento (via ppu_rules do PSL1GHT)
source/main.c                telas (créditos, menu, chat, ajustes), layout, laço
source/input.c / input.h     controle + teclado USB, hold do Círculo, eventos
source/fb.c / fb.h           framebuffer XRGB duplo-buffer + texto FreeType
data/sfo.xml                 metadados do PARAM.SFO
data/ICON0.PNG               ícone do XMB (320x176, gerado por tools/gen_icon.py)
data/fonts/                  Inter-Regular.ttf embarcada no PKG
tools/preview/               framebuffer falso + FreeType de host para previews
.github/workflows/build.yml  compilação e artefato no GitHub Actions
```

## O que foi verificado e o que não foi

Verificado neste repositório:

- compilação cruzada com o SDK fixado, sem warnings;
- geração do EBOOT.BIN (SELF NPDRM, magic `0x53434500`) e do PKG, com
  `USRDIR/fonts/Inter-Regular.ttf` no pacote;
- desenho de todas as telas pelo preview no host, com a Inter via FreeType;
- lógica de entrada testada no host com relatórios falsos de controle e teclado:
  hold do Círculo em 0%/20%/70%/100% com saída só aos 5 s, toque curto gerando
  `EV_CANCEL`, START sem encerrar, e tradução de letras, espaço, acento
  (Latin-1), backspace, Enter, Shift+Enter, Esc e setas;
- redução medida de redesenhos ociosos no harness (seção Desempenho).

**Não verificado:** execução em um PS3 real. Não há console no ambiente de build,
então continuam pendentes de confirmação no hardware:

- segurar o Círculo por 5 s encerrando de fato o aplicativo;
- leitura real do teclado USB (incluindo acentos conforme o layout do console);
- fluidez e nitidez em 720p no console;
- ausência do arquivo da fonte (fallback bitmap).

Se algo falhar na instalação, o código de erro do Package Manager (por exemplo
`0x8002xxxx`) indica a causa — anote-o antes de tentar variantes.

## Próximas fases (fora do escopo desta entrega)

- Ponte com um serviço de IA próprio, com a chave ficando no servidor — nunca no PKG.
- Respostas da IA no histórico e indicador de "pensando".
- Configuração local em `/dev_hdd0/game/CHATGPT01/`.
- Suporte a mouse USB com cursor visual.

## Licença

Código deste repositório: MIT (ver `LICENSE`). O PSL1GHT e o SDK ps3dev são
projetos independentes, não afiliados à Sony.
