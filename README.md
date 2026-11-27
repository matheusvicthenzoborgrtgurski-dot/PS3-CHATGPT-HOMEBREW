# PS3 CHATGPT — Fase 0

Homebrew nativo para PlayStation 3 escrito em **C** com **PSL1GHT**, empacotado como
PKG instalável. Esta fase é apenas um teste de boot: o aplicativo abre em tela cheia
e mostra

```
PS3 CHATGPT — SYSTEM ONLINE
```

Não há rede, não há API de IA e não há credenciais neste repositório.

![Tela do aplicativo renderizada pelo mesmo código-fonte no PC](docs/preview.png)

> A imagem acima foi gerada compilando `source/main.c` no host com o framebuffer
> simulado em `tools/preview/` (1280x720). Ela mostra exatamente o que o código
> desenha, mas **não** é uma captura de um PS3 real.

## Escopo da Fase 0

- Aplicativo PPU nativo (`ppu-gcc`), sem interpretador, sem runtime externo.
- Renderização direta no framebuffer XRGB do RSX (`libgcm_sys` + `libsysutil`),
  com fonte bitmap 5x7 embutida — nenhum asset além do `ICON0.PNG`.
- Saída limpa: sai pelo botão **START** do controle ou pelo menu do XMB.
- Pacote NPDRM assinado com as ferramentas do PSL1GHT (`make_self_npdrm` +
  `package_finalize`), que é o formato que o HEN instala.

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

Motivo da escolha: é o SDK completo (toolchain, PSL1GHT e as libs de sistema) já
pré-compilado, com os utilitários de host que o `ppu_rules` do PSL1GHT usa para
gerar EBOOT.BIN e PKG (`make_self_npdrm`, `sfo`, `pkg`, `package_finalize`). Isso
elimina a compilação do toolchain do zero e torna o build do GitHub Actions
reprodutível — o workflow baixa o arquivo e **valida o SHA-256 antes de usar**.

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

Requisitos de host (Linux x86-64): `make`, `gcc`, e as libs usadas pelos
utilitários de assinatura (`libgmp10`, `libssl3`, `zlib1g`).

Saídas:

| Arquivo | Uso |
| --- | --- |
| `dist/PS3-CHATGPT-TEST.pkg` | pacote NPDRM finalizado — **use este no PS3 com HEN** |
| `dist/PS3-CHATGPT-TEST-debug.pkg` | pacote não finalizado (revisão `0x0000`), para inspeção/depuração — não é o pacote de instalação |
| `dist/SHA256SUMS.txt` | hashes dos pacotes |

Identidade do pacote: `TITLE_ID = CHATGPT01`,
`CONTENT_ID = UP0001-CHATGPT01_00-0000000000000000`,
título no XMB `PS3 CHATGPT - Fase 0`.

## Integração contínua

`.github/workflows/build.yml` roda em `ubuntu-24.04`, baixa o SDK fixado, confere
o SHA-256, compila com `make dist` e publica o artefato **`PS3-CHATGPT-TEST`**
com:

- `PS3-CHATGPT-TEST.pkg` (instalável no HEN)
- `PS3-CHATGPT-TEST-debug.pkg`
- `SHA256SUMS.txt`

O workflow roda em `push` na `main`, em pull requests e por `workflow_dispatch`.
O artefato fica na aba **Actions → execução → Artifacts**.

## Instalar no PS3 (HFW 4.93 + HEN)

1. Ligue o console com HFW 4.93 e ative o **HEN** (ícone *Enable HEN* no XMB).
2. Copie `PS3-CHATGPT-TEST.pkg` para a raiz de um pendrive FAT32, ou para
   `/dev_hdd0/packages/` via FTP.
3. Abra **Package Manager → Install Package Files → Standard** e instale o PKG.
4. O ícone *PS3 CHATGPT - Fase 0* aparece na coluna **Game**; inicie por ele.
5. **START** no controle ou sair pelo XMB encerra o aplicativo.

## Estrutura

```
Makefile                     build + empacotamento (via ppu_rules do PSL1GHT)
source/main.c                aplicativo: tela, fonte bitmap, loop, saída
source/fb.c / fb.h           framebuffer XRGB duplo-buffer sobre RSX/sysutil
data/sfo.xml                 metadados do PARAM.SFO
data/ICON0.PNG               ícone do XMB (320x176, gerado por tools/gen_icon.py)
tools/gen_icon.py            gerador do ícone, sem dependências
tools/preview/               framebuffer falso para ver a tela no PC
.github/workflows/build.yml  compilação e artefato no GitHub Actions
```

Para regerar a imagem de referência:

```bash
python3 tools/gen_icon.py
gcc -O1 -Wall -Wextra -std=gnu99 -Itools/preview -Isource \
    source/main.c tools/preview/fb_stub.c -o /tmp/preview
PREVIEW_OUT=/tmp /tmp/preview   # escreve /tmp/preview.ppm
```

## O que foi verificado e o que não foi

Verificado neste repositório:

- compilação cruzada com o SDK fixado, sem warnings;
- geração do EBOOT.BIN (SELF NPDRM, magic `0x53434500`) e do PKG;
- conteúdo do pacote (`PARAM.SFO`, `ICON0.PNG`, `USRDIR/EBOOT.BIN`), campos do
  SFO e do `CONTENT_ID`;
- desenho da tela por meio do preview no host.

**Não verificado:** execução em um PS3 real. Não há console no ambiente de build,
então a instalação e a exibição em hardware precisam ser confirmadas por você.
Se a instalação falhar, o código de erro do Package Manager (por exemplo
`0x8002xxxx`) indica a causa — anote-o antes de tentar variantes.

## Próximas fases (fora do escopo desta entrega)

- Entrada de texto (OSK do sistema) e teclado virtual.
- Leitura de configuração local (`/dev_hdd0/game/CHATGPT01/`).
- Chamada HTTP a um backend próprio, com a chave ficando no servidor — nunca no PKG.

## Licença

Código deste repositório: MIT (ver `LICENSE`). O PSL1GHT e o SDK ps3dev são
projetos independentes, não afiliados à Sony.
