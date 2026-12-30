<div align="center">

<h1><img src="docs/media/logo.png" alt="CrunchVita" width="560"></h1>

**Seu anime, em casa no PS Vita. App nativo, com botões ou toque e a sua própria conta da Crunchyroll.**

[![CI](https://img.shields.io/github/actions/workflow/status/vitaenterprise/crunchvita/ci.yml?branch=main&label=CI)](https://github.com/vitaenterprise/crunchvita/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/vitaenterprise/crunchvita?include_prereleases)](https://github.com/vitaenterprise/crunchvita/releases)
[![Downloads](https://img.shields.io/github/downloads/vitaenterprise/crunchvita/total)](https://github.com/vitaenterprise/crunchvita/releases)
[![License](https://img.shields.io/badge/license-MIT-F23A6B.svg)](LICENSE)
[![PS Vita](https://img.shields.io/badge/PS%20Vita-HENkaku%20%7C%20Ens%C5%8D-3A1425)](#instalar)

[English](README.md) · [Español](README.es.md) · Português

<img src="docs/media/hero.pt.jpg" alt="CrunchVita em um console portátil, com a tela de Início" width="800">

[**Baixar o VPK**](https://github.com/vitaenterprise/crunchvita/releases) · [Instalar](#instalar) · [Controles](#controles) · [Como funciona](#como-funciona) · [Colaborar](CONTRIBUTING.pt-BR.md)

</div>

Um cliente não oficial e nativo da Crunchyroll, feito para o console: não é um site dentro de uma janela. Suas listas, seus perfis e o
ponto em que você parou em cada episódio são os da sua conta.

> **Estado:** beta. Testado em um **PS Vita 2000 com firmware 3.60**. Falta testar o firmware 3.65, o PS TV e outros modelos:
> [conte como foi](https://github.com/vitaenterprise/crunchvita/issues).

## O que oferece

- **Episódios com legendas** em 480p, com a sua própria conta.
- **Áudio e legendas do seu jeito**: mude dentro do reprodutor.
- **Pule aberturas, resumos e encerramentos**, à mão ou automaticamente, e vá direto ao próximo episódio.
- **Continue de onde parou**: o progresso e a *Minha lista* ficam na sua conta.
- **Perfis**, com ou sem PIN, e um padrão se você quiser.
- **Entre com um código QR**: a senha nunca é digitada no console.
- **Busca** com teclado próprio e resultados enquanto você digita.
- **Botões ou toque**: tudo funciona só com um dos dois.
- **Atalhos na LiveArea** para continuar, sua lista e buscar.
- **Português, inglês e espanhol.**

| Série | Busca |
|---|---|
| ![Série](docs/media/details.pt.jpg) | ![Busca](docs/media/keyboard.pt.jpg) |
| **Primeira vez** | **Ajustes** |
| ![Primeira vez](docs/media/setup.pt.jpg) | ![Ajustes](docs/media/settings.pt.jpg) |

## Instalar

Você precisa de um console com HENkaku ou Ensō e de uma conta da Crunchyroll com acesso ao que quer ver.

1. Nos ajustes do HENkaku, ative **Enable Unsafe Homebrew**.
2. Baixe [kubridge.skprx](https://github.com/bythos14/kubridge/releases), copie para `ur0:tai/`, adicione a linha `ur0:tai/kubridge.skprx` abaixo de `*KERNEL` em
   `ur0:tai/config.txt` e reinicie o console.
3. Baixe o VPK em [Releases](https://github.com/vitaenterprise/crunchvita/releases), copie para o console e instale com o VitaShell.
4. Abra o CrunchVita. Ele verifica os passos acima e oferece baixar o **módulo do Widevine** (8 MB) dos servidores do Google.
5. Leia o código QR com o celular, ou entre em `crunchyroll.com/activate` e digite o código da tela.

O módulo do Widevine é do Google e **não vem incluído**. Se preferir um PC, execute `python3 tools/cdm.py` e copie `libwidevinecdm.so` para
`ux0:data/crunchvita/`.

Para atualizar, instale a versão nova por cima. A sessão e os ajustes são mantidos.

## Controles

| Para | Aperte |
|---|---|
| Mudar de seção | L e R |
| Abrir ou aceitar | ✕ |
| Buscar | △ |
| Atualizar | START |
| Voltar | ○ |
| **No reprodutor:** pausar | ✕ ou START |
| Pular 10 s | Esquerda e direita |
| Pular 85 s, a duração de uma abertura | L e R |
| Pular abertura ou encerramento | △ |
| Próximo episódio | □ |
| Áudio e legendas | SELECT |

O rodapé da tela sempre mostra o que cada botão faz. Nos consoles que aceitam com ○, ✕ e ○ são trocados.

## Como funciona

```text
Crunchyroll ── HTTPS ──▶ CrunchVita ── vídeo cifrado ──▶ módulo Widevine do Google (sem modificar)
                             ▲                                       │
                             └──── imagem e som, na memória ─────────┘
                                                                     │ chamadas do Linux
                                      kubridge + uma pequena ponte de kernel (kernel/)
```

O Vita não tem Widevine próprio. O CrunchVita carrega o módulo de Linux ARM, fornece as funções de sistema que ele espera e pede à
Crunchyroll uma licença com a sua conta, como qualquer outro reprodutor. O vídeo é decodificado pelo processador, dentro do módulo. Mais detalhes, em
inglês, em [cdm/](cdm/README.md) e [kernel/](kernel/README.md).

## Limites

- Sem downloads, sem extrair chaves e sem salvar vídeo, de propósito. Não libera nada que o seu plano não inclua.
- 480p. 720p fica apertado demais para o processador do console.
- A Crunchyroll pode mudar sua API privada sem avisar: os vídeos podem parar de funcionar até sair uma atualização.
- Usar um app não oficial pode ir contra os termos da Crunchyroll. Use por sua conta e risco.

## Se algo der errado

| Acontece isto | Tente |
|---|---|
| Pede a permissão ou o kubridge | Repita os passos 1 e 2 e reinicie o console |
| Aparelhos demais | Pare de assistir em outro aparelho e tente de novo |
| Nada carrega e fala da data | Acerte a data e a hora do console |
| Sem conexão | Verifique o Wi‑Fi: o app tenta sozinho quando ele volta |
| Fecha sozinho | Copie `ux0:data/crunchvita/log.txt` antes de abrir de novo e [avise aqui](https://github.com/vitaenterprise/crunchvita/issues) |

## Privacidade

Sem telemetria e sem servidores nossos. O app fala com a Crunchyroll, com o Google para o módulo do Widevine e com o GitHub para os dados
públicos de cliente que precisa ao entrar. Sua sessão fica em `ux0:data/crunchvita/sesion.json`: **nunca compartilhe esse arquivo**.
O registro não guarda títulos, buscas, códigos nem dados da conta, mas leia antes de compartilhar.

## Compilar

```bash
git clone https://github.com/vitaenterprise/crunchvita.git && cd crunchvita
tools/setup-vitasdk.sh "$HOME/vitasdk"      # só uma vez; Linux
export VITASDK="$HOME/vitasdk" PATH="$HOME/vitasdk/bin:$PATH"
cmake -S . -B build && make -C build        # build/crunchvita.vpk
sh tests/run.sh                             # testes no PC
```

Para colaborar: [CONTRIBUTING.pt-BR.md](CONTRIBUTING.pt-BR.md).

## Agradecimentos

O CrunchVita existe porque outros chegaram antes:

- **[Breezyslasher](https://github.com/Breezyslasher)**, que fez o Widevine funcionar no Vita com o [VitaSurf](https://github.com/Breezyslasher/VitaSurf) e adicionou InputStream Adaptive com Widevine ao Kodi para Vita. Esse
  trabalho e suas notas públicas provaram que era possível.
- **[SilverCrow2323](https://github.com/SilverCrow2323)**, por levar o [Kodi](https://github.com/SilverCrow2323/kodi-vita) ao Vita.
- **[bythos14](https://github.com/bythos14/kubridge)** e **[TheFloW](https://github.com/TheOfficialFloW)**, pelo kubridge e pelo so_util: a forma de carregar código de Linux no Vita.
- **[VivoTube](https://github.com/hamburger101/VivoTube)** e **[YouVita](https://github.com/vitaenterprise/youvita)**, pelo motor de rede, MP4 e interface.
- **[crunchy-labs](https://github.com/crunchy-labs)** e **[Crunchyroll-Plus](https://github.com/Crunchyroll-Plus/crunchyroll-docs)**, por documentar a API.
- **[Princess-of-Sleeping](https://github.com/Princess-of-Sleeping)** e a **[wiki do HENkaku](https://wiki.henkaku.xyz)**, pelo que se sabe do kernel.
- **[VitaSDK](https://vitasdk.org)**, **[taiHEN](https://github.com/yifanlu/taiHEN)** e **[vita2d](https://github.com/xerpi/libvita2d)**, a base de tudo, e o [vitacompanion](https://github.com/devnoname120/vitacompanion), usado nos testes.

## Licença

[MIT](LICENSE). Outros componentes: [NOTICE](NOTICE). Não inclui código do VitaSurf nem do Kodi.

Sem relação com Crunchyroll, Sony ou Google. Os títulos e as ilustrações das capturas são de seus donos.
