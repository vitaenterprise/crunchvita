# Como colaborar

[English](CONTRIBUTING.md) · [Español](CONTRIBUTING.es.md) · **Português**

Você pode testar em outros consoles (3.65, PS TV, PS Vita 1000), [relatar problemas](https://github.com/vitaenterprise/crunchvita/issues), melhorar as traduções ou enviar código.
O código e os comentários estão em espanhol. Para mudanças grandes, abra antes uma issue.

## Onde está cada coisa

| Caminho | O que é |
|---|---|
| `src/ui/` | Telas, teclado e toque |
| `src/api/` | API da Crunchyroll, catálogo, erros, traduções (`textos.cpp`) e download do módulo do Widevine |
| `src/ver/` | Reprodutor |
| `cdm/`, `kernel/` | [Anfitrião do módulo](cdm/README.md) e [ponte de kernel](kernel/README.md) |
| `motor/` | Rede, JSON, MP4 e threads, baseado no VivoTube |
| `tests/` | Testes no PC: `sh tests/run.sh` |
| `tools/` | `cdm.py` obtém o módulo; `imagenes.py` e `letras.py` geram imagens e fonte |

## Regras

1. **Nada de extrair chaves, baixar, salvar vídeo ou contornar uma licença.** Essas contribuições não são aceitas.
2. **Nunca bloqueie a thread principal**, a que desenha. Rede, arquivos, JSON e o módulo vão em outras threads.
3. **Teste o vídeo e o módulo em um console real.** Compilar não basta, e emuladores não carregam plugins de kernel.
4. **Tudo funciona só com botões e só com o toque.**
5. **Todo texto visível usa `T("…")`** e tem sua linha em `src/api/textos.cpp`, nos três idiomas.
6. **Nada de arquivos da Sony ou do Google, tokens ou dados pessoais.** Código copiado deve ser compatível com MIT e constar no `NOTICE`.

Um pull request aceito pode entrar como um commit novo que cita você. As contribuições usam a [licença MIT](LICENSE).
