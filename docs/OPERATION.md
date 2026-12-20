# Manual do operador

![Mesa de direção](img/mesa-programa.png)

## A tela
| Área | Função |
|---|---|
| Barra superior | Perfil de produção, CPU/RAM/FPS, **COMP** (quadros perdidos na composição — GPU) e **COD** (quadros descartados pelo codificador — CPU), gravação e transmissão com cronômetro, bitrate e perdas |
| PROGRAMA | A saída real (o que é gravado/transmitido), com o nome do que está **NO AR**, a transição pendente e o estado das saídas. Moldura vermelha = gravando ou transmitindo |
| CORTE E TRANSIÇÃO | O que é **PRÓXIMO** (selecionado), o que está **NO AR**, os botões **CORTE** e **AUTO** com o efeito exato descrito abaixo deles, tipo e duração da transição, **FADE PARA PRETO** |
| GRÁFICOS | Identificações (lower thirds, tarjas, títulos) e logotipos preparados; um botão por item: EXIBIR / ENTRANDO / NO AR / SAINDO |
| FONTES | Grade permanente com miniaturas ao vivo de câmeras, telas, mídias e composições |
| ÁUDIO | Um canal por entrada + medidor **PGM** (o mix que sai) |
| Rodapé | Último aviso/erro; "Histórico" mostra os anteriores |

## Cores
- **Verde** — selecionado (próximo). **Vermelho** — no ar. **Amarelo** — entrando (transição em curso).
- Laranja — gravando. Âmbar — aviso. Rosa hachurado — falha/desconectado (sempre com texto).

## Fluxo básico
1. Clique em um cartão: ele fica verde (PRÓXIMO).
2. **CORTE** (Enter) troca na hora; **AUTO** (Espaço) faz a transição escolhida.
3. Duplo clique no cartão pode cortar ou transicionar direto (configurável no painel).
4. Durante uma transição ou FTB, novos comandos são recusados até o fim (evita estados ambíguos).
5. Trocar a fonte no ar nunca interrompe a gravação nem a transmissão.

Colocar uma fonte individual no ar não altera nenhuma composição. Para editar uma composição, clique com o botão direito → *Editar composição…*; se ela estiver no ar, as mudanças aparecem imediatamente (aviso em vermelho no editor).

![Transição](img/transicao.png)

## Fontes
*Adicionar* (grade) → Câmera, Tela inteira, Janela, Vídeo/vinheta, Imagem, Apresentação (sequência de imagens), Cor. *Entrada* (mesa de áudio) → Microfone, Áudio do computador.
- Cada dispositivo só pode ser usado por uma fonte (evita áudio duplicado e conflito de driver).
- *Propriedades…* → dispositivo, arquivo, **atraso de vídeo** (0–500 ms), uso do áudio da fonte, comportamento da mídia e *Configurações avançadas* (resolução, FPS, formato e demais opções do driver, aplicadas ao vivo).
- Vídeos/vinhetas: loop, reiniciar ao entrar no ar, ao terminar: manter último quadro / preto / **voltar automaticamente à fonte anterior**. Controles rápidos no cartão: reproduzir/pausar, reiniciar; tempo restante e barra de progresso.
- Cartão em erro mostra o motivo (ex.: "Dispositivo 'HD Pro Webcam C920' não encontrado") e oferece **Reconectar**.
- *Pausar miniatura* libera o dispositivo enquanto a fonte estiver fora do ar.
- Arraste cartões para reordenar; a posição define o número usado nos atalhos.

### Girar / espelhar a imagem
Celular usado como webcam (Iriun, DroidCam, EpocCam…) costuma entregar a imagem **deitada** mesmo com o celular em pé. Clique com o botão direito na fonte → **Girar / espelhar imagem** → *Girar 90° para a direita* (ou esquerda, se ficar de cabeça para baixo). O mesmo ajuste está em Propriedades → Orientação, com a opção **Espelhar**. A fonte passa a ter a proporção em pé (ex.: 1080×1920) em todas as composições, na miniatura e no editor; fica salvo no perfil. Em produção 9:16, use "Preencher" na camada para ocupar a tela toda.

### Captura de tela e recursão
No Windows 10 2004+ o Marshalls Studio fica oculto das capturas de tela (Configurações → Interface), evitando o "espelho infinito". Em outros sistemas, capture outro monitor ou minimize o estúdio.

## Composições
Editor com render ao vivo, camadas (de baixo para cima), arrastar para mover, puxar o canto para redimensionar (Shift mantém proporção), áreas de segurança, campos numéricos e layouts prontos: tela cheia, lado a lado, três, grade 2×2, apresentador+convidado, tela+câmera (PiP), apresentação+câmera lateral, destaque+duas, e os layouts **com fundo**: fundo + duas câmeras lado a lado, fundo + três, fundo + PiP, empilhado (duas/três câmeras uma sobre a outra — ideal para 9:16) e fundo + duas empilhadas. Nos layouts com fundo a **primeira camada** é o fundo em tela cheia (imagem, vídeo, tela ou outra câmera). O botão **Fundo** leva a camada selecionada para baixo de todas, em tela cheia e preenchendo. "Preencher" corta o excedente em vez de deixar barras. O editor usa a proporção do formato do perfil (16:9, 9:16…).

**Enquadramentos de TV** (aba própria no editor; a lista mostra só os do formato do perfil — 16:9 ou 9:16): entrevista (fundo + 2 câmeras), apresentador + telão (fundo + tela + câmera), debate (fundo + 3 câmeras), videochamada 2×2 (fundo + 4) e tela/câmera com moldura. A camada 1 é o fundo; as janelas ganham **moldura** e deixam a parte de baixo livre para lower thirds e letreiro. Em "Camada selecionada → Moldura" escolha a espessura (px em uma saída 1080p; acompanha a resolução) e a cor de cada camada — também nos layouts comuns. A moldura contorna a caixa da camada: com "Preencher" ligado ela encosta na imagem.

Exemplo — duas câmeras sobre um fundo: Adicionar → Composição → layout "Fundo + duas lado a lado" → camada 1 = imagem/vídeo de fundo, camadas 2 e 3 = câmeras.

![Editor de composição](img/editor-composicao.png)

## Gráficos
Prepare antes do programa uma identificação por participante (nome, cargo, empresa, texto secundário, logotipo, cores, fonte, posição, tamanho, animações de entrada/saída, duração no ar ou "até remover"). A pré-visualização do editor é gerada pelo mesmo renderizador da saída.

Estilos disponíveis:

| Estilo | Uso |
|---|---|
| Lower third | Nome + cargo em placa com faixa de destaque |
| Telejornal | Nome na caixa de destaque, cargo/empresa na placa abaixo |
| Selo + barra | Etiqueta pequena acima (ex.: ENTREVISTA) + barra com nome e cargo |
| Moderno | Sem fundo: nome com sombra, sublinhado na cor de destaque |
| Tarja | Faixa inferior com etiqueta |
| Faixa de ponta a ponta | Ocupa a largura toda; bloco de destaque com logotipo ou etiqueta |
| Plantão / urgente | Selo (URGENTE por padrão) + manchete grande |
| Título / chamada | Título centralizado |
| Letreiro rolante | Rodapé com rótulo à esquerda (ex.: AGORA) e textos passando continuamente; um texto por linha; velocidade lenta/normal/rápida |
| Relógio + AO VIVO | Selo com ponto e texto (AO VIVO por padrão) + hora atual (opção de segundos), atualizada sozinha; vai para o canto superior |

Todos funcionam em 16:9 e 9:16 e podem ficar no ar ao mesmo tempo (ex.: identificação + letreiro + relógio). A pré-visualização do letreiro mostra o início do texto; na saída ele corre.
Durante o programa: EXIBIR/NO AR por item, Alt+1…9 por posição, *Limpar tudo* (Alt+0). Gráficos permanecem no ar através de cortes e transições.

![Editor de identificação](img/editor-identificacao.png)

## Áudio
- Fader (−∞ a +10 dB), **mute** (vermelho), **monitoramento** (fone azul: só monitorar / monitorar e enviar), **FX** (dispositivo, sincronização, roteamento e processamento).
- Status do canal: ATIVO, SEM SINAL (silêncio > 1,5 s), MUDO, CLIP, FORA DO AR (áudio de mídia que não está no programa), SEM DADOS / DESCONECTADO (+ Reconectar).
- O medidor do canal mostra o sinal mesmo com mute (acinzentado) para o operador saber que o microfone está vivo.
- **PGM** mede exatamente o que é gravado e transmitido.
- Processamento por canal: ganho, supressão de ruído, gate, EQ de 3 bandas, compressor, limitador (aplicados ao vivo; Cancelar restaura).
- Avisos automáticos: mesmo dispositivo capturado duas vezes; monitoramento com captura de áudio do computador (risco de eco).

## Sincronização e atrasos — quatro coisas diferentes
| Ajuste | Onde | Efeito |
|---|---|---|
| Atraso de áudio por entrada | FX do canal → Sincronização | Atrasa o áudio daquela entrada em relação às demais fontes (ex.: microfone chegando antes da imagem da câmera) |
| Atraso de vídeo por fonte | Propriedades da fonte | Atrasa a imagem (ex.: áudio chegando depois da imagem) |
| Atraso intencional da transmissão | Configurações → Transmissão | Atrasa toda a transmissão (segurança/edição ao vivo). Não afeta a gravação local |
| Buffer do codificador / latência da rede e plataforma | — | Não controláveis pelo aplicativo |

Observação: em arquivos de mídia (e placas de captura com áudio embutido) o libobs sincroniza o vídeo ao relógio do próprio áudio da fonte; para mudar a relação entre os dois use o **atraso de vídeo**.

Como testar a sincronia: grave uma claquete (bater palmas diante da câmera) e verifique no arquivo; ajuste o atraso do microfone ou o de vídeo da câmera até o som coincidir com a imagem.

## Gravação
GRAVAR / PARAR GRAVAÇÃO (parar sempre pede confirmação). Formato MKV recomendado (sobrevive a quedas de energia; cópia MP4 automática opcional). Trilha 1 = programa; trilhas 2–6 = cada microfone isolado (para pós-produção). O estúdio verifica o espaço livre antes de iniciar e encerra a gravação com segurança se cair abaixo do mínimo configurado. A gravação continua mesmo que a transmissão caia.

## Formato (16:9, 9:16, 1:1, 4:5)
Configurações → Vídeo → **Formato da produção**: 16:9 (1920×1080 / 1280×720), **9:16 vertical** (1080×1920 / 720×1280 — Reels, Shorts, TikTok, live do Instagram), 1:1, 4:5 ou personalizado. Logo abaixo, **Qualidade da saída** escolhe o que vai para a live e a gravação, sem digitar números: **Máxima** (igual à produção, ex.: 1080p — use bitrate de 6000 kb/s), **Equilibrada** (720p, padrão, 4500 kb/s) ou **Leve** (480p, internet fraca); a resolução acompanha o formato (ex.: Máxima no 9:16 = 1080×1920). O formato vale para tudo: programa, gravação, transmissão, composições e gráficos. Recomenda-se um perfil por formato (ex.: "Podcast 16:9" e "Live Vertical") — as composições de um formato não se adaptam automaticamente ao outro. Não é possível gerar 16:9 e 9:16 ao mesmo tempo (o libobs 30.2 tem um único canvas).

## Transmissão
Configurações → Transmissão: até **4 destinos simultâneos** (ex.: YouTube + Facebook + Instagram), cada um com nome, plataforma (YouTube, Twitch, Facebook, Instagram, personalizado), servidor e chave própria; marque/desmarque para incluir ou não na próxima live. A codificação (bitrate, keyframe, codificador) é **única e compartilhada**: o vídeo é codificado uma vez e enviado a todos — o custo de CPU/GPU é o de uma transmissão, mas o upload soma (ex.: 3 destinos × 6 Mb/s ≈ 18 Mb/s + margem; a validação avisa). TRANSMITIR inicia todos os destinos marcados; se um falhar, os outros continuam. A seta ▾ ao lado de TRANSMITIR mostra o estado de cada destino e permite parar/iniciar um destino sem derrubar os demais. Instagram: a chave muda a cada live (gere no app/Live Producer), exige RTMPS e formato vertical.

Demais opções: chave (guardada fora do perfil e nunca registrada em logs), codificador, bitrate, keyframe, atraso e reconexão. A validação ao vivo mostra erros (ex.: Facebook exige RTMPS) e avisos (bitrate acima do recomendado). Durante a transmissão: tempo, kb/s efetivo, quadros perdidos e %; "RECONECT." indica tentativa de reconexão. Encerrar pede confirmação.

![Gravando e transmitindo](img/gravando-transmitindo.png)

## Atalhos padrão
| Tecla | Ação |
|---|---|
| Enter | Corte para a fonte selecionada |
| Espaço | Transição automática |
| B | Fade para preto / voltar |
| 1…9 | Selecionar fonte 1…9 da grade |
| Ctrl+1…9 | Colocar fonte 1…9 no ar (corte) |
| Alt+1…9 | Exibir/remover gráfico 1…9 |
| Alt+0 | Remover todos os gráficos |
| F1…F8 | Mute do canal de áudio 1…8 |
| P / Shift+P | Reproduzir-pausar / reiniciar a mídia no ar |
| Ctrl+R | Iniciar gravação (encerrar pede confirmação) |
| Ctrl+Shift+L | Iniciar transmissão (encerrar pede confirmação) |

Editáveis em Configurações → Atalhos, com detecção de conflitos (atalhos em conflito ficam inativos). Combinações do sistema (Alt+F4, Ctrl+Q, Alt+Tab…) são bloqueadas. Atalhos não disparam enquanto se digita em um campo ou com diálogos abertos.

## Perfis
O seletor "Perfil" guarda conjuntos completos (fontes, composições, gráficos, áudio, saídas, atalhos, layout da tela). Trocar de perfil exige gravação e transmissão encerradas.

## Problemas comuns
| Sintoma | Causa provável / ação |
|---|---|
| COMP alto (vermelho) | GPU sobrecarregada: reduza canvas/FPS, miniaturas (Interface) ou fontes de alta resolução |
| COD alto | Codificador sobrecarregado: use Quick Sync/NVENC, reduza resolução de saída/FPS ou preset |
| Cartão "Sem sinal" | Dispositivo aberto mas sem quadros: verifique cabo/driver; "Reconectar" |
| Canal "SEM DADOS"/"DESCONECTADO" | Microfone desconectado: reconecte o USB e clique "Reconectar" |
| "Transmissão interrompida" | Mensagem traz o motivo (chave recusada, rede, servidor). A gravação local continua |
| Aviso de sessão anterior | O aplicativo foi encerrado inesperadamente; a configuração foi preservada e MKVs interrompidos são reproduzíveis |

Logs: menu da engrenagem → *Abrir pasta de logs*. Diagnóstico completo (versões, codificadores, estado das fontes): Configurações → Diagnóstico → *Copiar relatório*.
