# Caligo Modeler

Modelador 3D poligonal para Android, feito pela Kizuri Studio. Aplicativo nativo em Kotlin e C++ com renderização OpenGL ES 3.2.

## Baixar e instalar

A versão estável é publicada no canal oficial de releases da Kizuri Studio:

https://github.com/KizuriStudio/releases/releases/latest

O manifesto usado pelo atualizador fica em `caligo-modeler/latest.json` no mesmo repositório, separado por aplicativo.

Requisitos: Android 8.0 (API 26) ou superior com OpenGL ES 3.2. O aplicativo abre em modo paisagem.

Ao instalar pela primeira vez, permita a instalação de fontes desconhecidas para o navegador ou gerenciador de arquivos usado no download. Quem vem das builds de desenvolvimento precisa desinstalar a versão de teste antes de instalar a estável, porque a assinatura de produção é diferente. Depois de instalada a versão estável, as atualizações podem ser baixadas e instaladas pelo próprio aplicativo em Ajuda > Atualizações.

## Interface

Layout de área de trabalho em modo paisagem, com tema escuro neutro:

- Barra de menus no topo: Arquivo, Editar, Visualizar, Adicionar, Malha, Objeto, Cena e Ajuda.
- Coluna de ferramentas à esquerda: Pintura, Esculpir, Selecionar, Mover, Girar, Escalar, caixa de seleção e loop cut.
- Viewport central com seletor de modo e opções da ferramenta ativa.
- Gizmo de navegação 3D no canto superior direito do viewport: eixos X vermelho, Y verde e Z azul (negativos apagados) que giram com a câmera; toque em uma esfera para alinhar a vista e arraste para orbitar.
- Botões circulares abaixo do gizmo de navegação: aproximar, afastar, enquadrar tudo, enquadrar seleção e alternar perspectiva/ortográfica.
- Painel direito redimensionável com Outliner da cena e Propriedades (objeto, modificadores, cena, UV, precisão e arquivo). Arraste a divisória à esquerda para ajustar a largura (200 a 420 dp), arraste até o mínimo ou toque para recolher em uma aba lateral, e arraste a divisória entre Outliner e Propriedades para ajustar a altura. Largura, divisão e estado recolhido são salvos.
- Barra de status inferior com dica da ferramenta e estatísticas da malha.
- Gizmo 3D no estilo Blender: setas com pontas cônicas para mover, anéis para girar e cubos para escalar, com destaque na alça ativa.

## Recursos da versão 1.7.0-dev

- Novidades da 1.7.0-dev (terceira parte, Fase 6): modo Pintura com ferramentas Pincel, Borracha, Conta-gotas, Preenchimento, Filtro de cor e Projeção de textura, pintura em textura e em cor de vértice por canto ou compartilhada, camadas de pintura com opacidade, oito modos de mistura, visibilidade, reordenação, renomeação e máscara com inversão e força, prévia ao vivo no viewport em modo Material ou Render, bake de cor, normal tangente, oclusão por raios e luz das luzes da cena em 256, 512, 1024 ou 2048 pixels, projeto v8 com camadas de pintura e leitura de arquivos v1 a v7, e exportação GLB com múltiplos materiais, UVs, cores por canto, PNG embutido, emissivo, opacidade, oclusão, normal e MR.
- Novidades da 1.7.0-dev (primeira parte, Fase 5): UV com múltiplas camadas por objeto, marcas de costura visíveis em vermelho no viewport, desdobramento por ângulo, conformal e mínimo esticamento, projeções cubo, cilindro, esfera e vista da câmera, empacotamento de ilhas com margem e rotação, costurar e soldar pela aresta selecionada, densidade de texel com cópia para todas as ilhas, transformar, alinhar, distribuir e espelhar, editor 2D sobre o viewport com seleção sincronizada com o 3D, visualização de esticamento e sobreposição e exportação de layout em SVG e PNG transparente.
- Novidades da 1.7.0-dev (segunda parte, Fase 6): materiais com mapas de cor base, normal, rugosidade e metalicidade (MR) e oclusão, forças de normal e oclusão, importação de imagens do aparelho com cópia para o projeto, sete texturas procedurais (ruído, Voronoi, onda, tabuleiro, gradiente, Musgrave e fractal), mapeamento UV, caixa, esfera, cilindro e objeto com escala, deslocamento e rotação, editor de materiais por nós com dez tipos (Saída, Principled BSDF, Imagem, UV Map, Mapeamento, Mistura de cor, Rampa de cor, Matemática, Bump e Normal Map) e compilação de mapas de cor, MR, oclusão e normal, modos de visualização Sólido, Material e Render no viewport e projeto v7 preservando imagens, emissivo, opacidade, forças, mapeamento e grafo de todos os slots, com leitura de arquivos v1 a v6. A terceira parte completa a fase com pintura de textura e vértice, camadas e bake.
- Correções da 1.7.0-dev (código 27): colapso e expansão do Outliner corrigidos (filhos de nó colapsado não aparecem mais no nível 0), hierarquia preservada ao deletar objeto pai (filhos mantêm o pai avô e o transform mundial, não mudam de tamanho), propriedades de material e textura carregam corretamente após importação GLB/GLTF, cores do viewport estáveis em qualquer ângulo de câmera (luzes padrão reduzidas, ambiente e tomemapping ajustados), suporte a extensões glTF: KHR_texture_transform, KHR_materials_unlit, KHR_materials_pbrSpecularGlossiness e KHR_lights_punctual.

- Novidades da 1.6.2-dev: no modo Objeto, o pivô padrão de giro e escala agora fica no centro da caixa delimitadora da geometria avaliada em mundo, mantendo a malha no lugar ao girar ou escalar, com as opções Cursor 3D e Origem do objeto preservadas. Novo modificador Remesh com modos Voxels, Blocos e Suavização, tamanho de voxel e iterações de suavização ajustáveis. Subdivisão ganhou níveis separados de Viewport e Render, com exportações OBJ, STL e GLB usando o nível de renderização. O Booleano ganhou resolvedor exato em aritmética racional para malhas pequenas, com faces coplanares, solda e correção de junções em T, mantendo o caminho tolerante para malhas densas.
- Novidades da 1.6.1-dev: a importação OBJ, STL, GLB e GLTF agora cria um objeto raiz vazio com o nome do arquivo e coloca todas as partes ou nós de topo como filhos, formando uma árvore no Outliner; selecionar, mover, girar ou escalar essa raiz transforma o modelo inteiro. Transformações de objetos filhos usam o espaço do pai, o pivô e o enquadramento da seleção consideram o mundo e os descendentes, e a exportação OBJ e STL aplica a matriz completa da hierarquia.
- Novidades da 1.6.0-dev: Fase 4 dos modificadores de produção com Parafuso (Screw), Arame (Wireframe), Decimar (colapso por erro quadrático, planar por ângulo e limite opcional de triângulos), Encolher no alvo (superfície, vértice mais próximo ou normal, com deslocamento), Gaiola (Lattice por interpolação trilinear), Curva (dobrar ou esticar ao longo de outro objeto pela ordem dos vértices), Pele (volume ao redor das arestas com raio e suavização), Multirresolução e Subdivisão com creases e opção de manter cantos totalmente vinculados. Deformar simples ganhou Dobrar e Esticar além de Torção e Afunilamento em qualquer eixo; Moldar em forma ganhou escolha de eixo do cilindro; Deslocar ganhou ruído, Voronoi e cor de vértice com coordenadas de objeto, UV ou globais; Fundir ganhou modo de centro do grupo; Suavizar ganhou eixo; Booleano aceita coleção inteira e tolerância de solda; e a pilha de modificadores ganhou aplicação individual por prefixo, cópia entre objetos e presets salvos no projeto (arquivo v5 com presets). Corrige o carregamento de projetos com modificadores de tipo acima de 4 e o laço do Fundir em grupos de vértices.
- Novidades da 1.5.0-dev: Fase 3 da modelagem avançada com faca interativa e snap magnético em vértice, aresta, face, ponto médio, incremento e rotação; Knife Project por outro objeto; bisect com preenchimento e escolha do lado mantido; deslizar aresta e vértice; loop cut com múltiplos cortes, deslize e anel; inserir com profundidade; Grid Fill; ponte entre faces e loops com segmentos e torção; extrudar ao longo de eixo com componente normal; girar perfil com eixo personalizado, duplicação e fusão de extremos; bisel com perfil, porcentagem e ângulo limite; esfera, cisalhamento, achatamento, aleatorizar e suavizar vértices; rasgar, dividir seleção e dividir por aresta; soldar, fundir seleção por distância e remover degeneradas; seleções por similaridade, contorno, não manifold, por lados e caminho mais curto; Cursor 3D como pivô e alvo de snap; trava de eixo e espelho de transformação; e ajuste dos últimos parâmetros da operação recente na nova aba Precisão. Também corrige a atualização do viewport e da escultura para aparecer imediatamente durante o arraste e depois de ações de menu, e acelera a escultura em malhas densas com atualização esparsa por pincelada e índice espacial mantido entre traços.
- Novidades da 1.4.0-dev: Fase 2 da escultura com pincéis Vinco, Dobrar, Esticar, Padrão e Máscara; simetria em X, Y e Z ao mesmo tempo; pressão e inclinação de caneta; máscara com inverter e limpar; topologia dinâmica com controle de detalhe; multirresolução com níveis esculpíveis; desfazer por pincelada guardando só os vértices alterados; importação GLB e GLTF com árvore de hierarquia, nós vazios e mesclagem de primitivas em um objeto com vários materiais; exportação GLB com hierarquia; Outliner em árvore com expandir, recolher e recuo por nível; duplicar e apagar respeitando filhos; transformação de objeto por matriz própria sem reconstruir a superfície durante o arraste; exportação de modelos fora da thread da interface; e viewport mais leve em malhas densas, sem limite artificial de geometria.
- Novidades da 1.3.0-dev: base de dados e renderização ampliada com vários materiais por objeto e atribuição por face, textura de cor base e propriedades PBR (rugosidade, metalicidade, emissivo e opacidade), UVs por canto com geração em caixa, cores por canto, grupos de vértices, marcas de aresta costura, viva, crease e peso de bisel, hierarquia pai e filho, coleções com visibilidade, malha avaliada em cache e projeto v4 com migração automática de arquivos v1 a v3. A escultura agora usa seleção por BVH, pincel localizado, atualização esparsa dos vértices e confirmação com estimativa antes de remalhar ou subdividir malhas densas.
- Novidades da 1.2.0-dev: modo Esculpir com os pincéis Desenhar, Inflar, Suavizar, Puxar, Achatar, Pinçar, Torcer e Camada; raio, força, direção Adicionar ou Subtrair e Simetria em X; anel do pincel no viewport; remalhagem por voxels com resolução ajustável; subdivisão Catmull-Clark para escultura; cada pincelada vira um passo de desfazer.
- Novidades da 1.1.0: primitivas Círculo, Grade e Icossfera; Criar face, Inflar ou encolher, Triangular faces, Poke faces (leque), Preencher buracos, Separar seleção e Simetrizar em X; menu Objeto com aplicar transformação, redimensionar por dimensões exatas, origem no centro da geometria, apoiar na grade, juntar objetos visíveis e separar partes soltas; modificadores Deformar simples (torção e afunilamento), Moldar em forma, Deslocar, Fundir e Suavizar; dimensões da malha ativa exibidas no painel Objeto.
- Manual completo integrado em Ajuda > Manual completo, com 19 capítulos para iniciantes: primeiros passos, tela, câmera, seleção, transformação, modelagem, modificadores, escultura digital, cores e materiais, pintura e bake, UV, atributos, grupos e cena, luzes e câmera, importar e exportar, projetos e autosave, atualizações, mouse e caneta, tutorial do primeiro modelo passo a passo e solução de problemas.
- Exportar PNG limpo: renderização fora da tela, sem grade, gizmo, marcadores de luz, contornos de seleção ou pontos de edição. Opções de tamanho tela, 2x e 4K, fundo escuro ou transparente, vista atual ou câmera da cena, com antialiasing MSAA quando o aparelho suporta.
- Atualizações pelo próprio aplicativo: consulta o manifesto `caligo-modeler/latest.json` do canal oficial da Kizuri Studio ao abrir e em Ajuda > Atualizações, baixa o APK com verificação SHA-256, confere pacote e assinatura de produção, pede a permissão de instalar aplicativos desconhecidos quando necessário e abre o instalador do Android via FileProvider. Projetos salvos e autosave são mantidos.
- Distribuição estável atual (1.0.2), assinada com chave de produção própria, separada da chave de desenvolvimento, e distribuída pelo repositório central `KizuriStudio/releases` com manifesto separado por aplicativo. O workflow de release no repositório de releases compila, confere a assinatura com apksigner e publica o APK e o manifesto do aplicativo.
- Animação de abertura própria do Caligo Modeler: logotipo horizontal da Kizuri Studio com o selo e o nome, aparece suavemente sobre o fundo escuro, fica na tela e some suavemente revelando o modelador. Toca em toda abertura do aplicativo, não pode ser pulada por toque ou botão voltar e respeita a escala de animação do sistema (0 mostra o quadro final por um instante).
- Importação de modelos em segundo plano com aviso de progresso em tela cheia, sem congelar a interface.
- Importação sem limites artificiais de vértices, triângulos ou faces: o limite é a memória do aparelho. O aplicativo reserva um orçamento com base na RAM total e, se a operação passar disso, explica o motivo em português, mantém a cena atual e não fecha.
- Leitura de GLB e GLTF com streaming de blocos direto do disco e leitura direta de acessores, reduzindo cópias na memória; limite de buffers e JSON validado antes de alocar.
- Renderização de malhas densas com superfície indexada e vértices suavizados compartilhados; em malhas muito densas, linhas de wireframe, silhuetas e pontos são limitados à seleção para manter a navegação fluida.
- Fase 8 em desenvolvimento (1.9.0-dev): curvas Bézier e texto 3D editável aparecem como linhas no viewport, texto e curvas são preservados ao salvar/reabrir, curvas podem ser convertidas em malha e o modo Arame fica disponível na barra de visualização.
- Fase 9 concluída (1.9.0-dev): armaduras persistentes com hierarquia de ossos, seleção e transformação, modos Armadura/Pose, vínculo de malha, pesos automáticos, deformação, quadros-chave interpolados e persistência. A publicação permanece no canal `dev`.
- Buffers de renderização entregues em ByteBuffers diretos entre o núcleo C++ e o OpenGL, sem cópias intermediárias em arrays Java.
- Autosave protegido: pausado quando a cena se aproxima do orçamento de memória do aparelho e durante importações; autosaves que passam da metade do orçamento ou estão corrompidos são descartados para o aplicativo nunca travar na tela inicial. Pilha de desfazer limitada em quantidade e memória.
- Avisos de erro de importação, leitura e gravação em português no núcleo C++, sem encerrar o aplicativo por falta de memória.

- Primitivas: cubo, esfera, cilindro, cone, toro, plano, círculo, grade e icossfera.
- Modos de edição: Objeto, Vértice, Aresta e Face, além do modo Esculpir.
- Escultura digital: pincéis Desenhar, Inflar, Suavizar, Puxar, Achatar, Pinçar, Torcer, Camada, Vinco, Dobrar, Esticar, Padrão e Máscara, com raio em pixels de tela, força, adicionar ou subtrair, simetria em X, Y e Z, pressão e inclinação de caneta, máscara com inverter e limpar e histórico por pincelada guardando só os vértices alterados.
- Topologia para escultura: remalhagem por voxels com resolução de 24 a 128, subdivisão Catmull-Clark, topologia dinâmica com detalhe ajustável e multirresolução com troca de níveis.
- Anel do pincel projetado no viewport durante a escultura.
- Seleção por toque, caixa de seleção, selecionar tudo, limpar e inverter.
- Transformação: mover, girar e escalar com alças 3D, trava de eixo X, Y e Z, alça central de escala uniforme, entrada de valor exato, espelho de transformação, pivôs por mediana ou centro da geometria no modo Objeto, cursor 3D, ativo, caixa ou origem e campos editáveis de posição, rotação (graus) e escala no painel Objeto.
- Snap magnético configurável na aba Precisão: alvos de vértice, aresta, face, ponto médio, incremento e rotação, com passo de incremento e giro ajustáveis, além do snap simples de grade de 0,25, giro de 15 graus e escala de 0,1. O valor da transformação aparece ao vivo no viewport.
- Operações de malha: extrudar, extrudar individual, extrudar ao longo, inserir face, inserir região, inserir com profundidade, bisel com largura, segmentos, perfil, porcentagem e ângulo limite, girar perfil em eixo padrão ou personalizado, criar face a partir de um contorno fechado, criar ponte entre faces e entre loops, Grid Fill, faca interativa com pontos magnéticos no viewport, Knife Project, cortar com linha e por plano com preenchimento e lado mantido, subdividir, loop cut com múltiplos cortes, deslizar aresta ou vértice, transformar vértices, rasgar, dividir seleção, dividir por aresta, soldar no centro ou no primeiro, fundir seleção por distância, remover faces degeneradas, mesclar, dissolver, duplicar, deletar, inverter normais, recalcular normais para fora, suavizar vértices, inflar ou encolher, triangular faces, poke faces em leque, preencher buracos, separar seleção, simetrizar em X, solidificar malha e fundir por distância.
- Ajuste da última operação: a aba Precisão mostra os parâmetros numéricos da operação recente para refazer o resultado sem desfazer tudo.
- Seleções inteligentes: similares por lados, normal, área, comprimento ou ângulo, contorno, não manifold, por lados e caminho mais curto.
- Edição proporcional com raio ajustável: mover, girar e escalar puxam os vértices vizinhos com queda suave.
- Modificadores: Espelho, Array, Subdivisão com creases e níveis de Viewport e Render, Solidificar, Triangular, Bisel, Booleano (objeto ou coleção, tolerância, faces coplanares e resolvedor exato em malhas pequenas), Deformar simples (torção, afunilamento, dobrar e esticar em X, Y ou Z), Moldar em forma (esfera, cilindro com eixo ou cubo), Deslocar (normais ou eixo, ruído, Voronoi ou cor de vértice), Fundir (primeiro ou centro do grupo), Suavizar (todas as direções ou por eixo), Parafuso, Arame, Decimar, Encolher no alvo, Gaiola, Curva, Pele, Multirresolução e Remesh (voxels, blocos e suavização).
- Importação OBJ, STL, GLB e GLTF com ajuste automático: o modelo é centralizado, apoiado na grade e redimensionado para caber em cerca de 2 unidades. Toda importação cria um objeto raiz vazio com o nome do arquivo e pendura as partes ou os nós de topo abaixo dele, então mover a raiz move o modelo inteiro. OBJ separa os grupos em filhos da raiz, STL vira uma malha filha e GLB e GLTF preservam a árvore de nós, nós vazios, transformações locais, hierarquia e materiais PBR, juntando várias primitivas do mesmo nó em um objeto com slots de material. A exportação GLB grava a hierarquia e os nós vazios visíveis.
- Operações de objeto: aplicar transformação na malha, redimensionar por dimensões exatas em X, Y e Z, mover a origem para o centro da geometria, apoiar na grade, juntar objetos visíveis na malha ativa e separar partes soltas em objetos próprios. O painel Objeto mostra as dimensões atuais da malha ativa.
- Cena com até 8 luzes dinâmicas: luz de ponto, luz do sol e spotlight, com cor, intensidade, alcance, abertura do facho, posição, direção e visibilidade. Marcadores de luz e câmera aparecem no viewport.
- Câmera da cena: salve a vista atual como câmera, volte para ela quando quiser e ajuste abertura, distância e ângulos.
- Exportação de PNG renderizado para Downloads/CaligoModeler, sem elementos de interface e com fundo opcional transparente.
- Suporte a mouse e caneta: roda para zoom, botão direito para orbitar e botão do meio para deslocar.
- Histórico de desfazer e refazer com vários passos no menu Editar e menu de contexto ao tocar e segurar um objeto na lista Cena.
- Autosave e recuperação de sessão: alterações não salvas são gravadas após 1,5 s de pausa e recuperadas na próxima abertura; o título mostra um marcador quando há alterações pendentes.
- Guia rápido integrado no menu Ajuda e na aba Arquivo do painel.
- Sombreamento por objeto: Plano, Automático (limite de 40 graus) ou Suave.
- Pilha de modificadores: reordenar com setas, ativar/desativar, remover, aplicar um modificador ou o prefixo da pilha, aplicar todos à malha, copiar a pilha para outro objeto e salvar ou aplicar presets.
- Seleção: modo substituir, somar ou subtrair, seleção encadeada, expandir, encolher, loop de arestas e anel de arestas.
- Modificadores não destrutivos com pilha reordenável, aplicação individual ou total, cópia entre objetos e presets salvos no projeto.
- Cor por objeto com seletor HSV: roda de matiz, círculo de saturação e valor, barra de valor, campos hexadecimais e RGB/HSV editáveis, comparação antes/depois, aplicação ao vivo, cancelar e cores recentes.
- Rugosidade e metalicidade por material.
- UV: camadas múltiplas por objeto gravadas no projeto, costuras visíveis no viewport, desdobramento por ângulo, conformal e mínimo esticamento, projeções cubo, cilindro, esfera e da vista, empacotamento com margem e rotação, costurar, soldar, densidade de texel, transformar, alinhar, distribuir, espelhar, editor 2D com sobreposição e esticamento e exportação de layout SVG ou PNG.
- Desfazer e refazer.
- Projetos próprios em `.caligo` (versão 8 com camadas UV, materiais completos, imagens, grafo de nós, camadas de pintura, presets de modificadores e leitura de versões anteriores) salvos no aparelho.
- Exportação de OBJ, STL e GLB (com materiais, UVs, texturas embutidas, emissivo e opacidade) para Downloads/CaligoModeler.
- Câmera com órbita, deslocamento, zoom, vistas alinhadas aos seis eixos (Topo, Base, Frente, Costas, Lado direito, Lado esquerdo), perspectiva/ortográfica e enquadramento.

## Controles

- Na ferramenta Selecionar, toque seleciona. Arraste fora de objetos para orbitar a câmera.
- Nas ferramentas Mover, Girar e Escalar, a transformação só começa quando o toque acerta uma alça do gizmo. Arrastar fora do gizmo orbita a câmera, como no Blender.
- A alça central do gizmo transforma no eixo livre; as setas, anéis e cubos X, Y e Z travam o eixo.
- Dois dedos deslocam a câmera e a pinça aproxima ou afasta, em qualquer ferramenta.
- Caixa armada: arraste com um dedo para marcar uma região.
- Loop cut: toque em uma aresta para inserir o corte; o campo T define a posição.
- Valor exato: use o botão Valor na faixa de opções para digitar o deslocamento, ângulo ou fator de escala.
- Escala uniforme: na ferramenta Escalar, arraste o cubo branco central do gizmo para aumentar ou reduzir todos os eixos juntos. O valor aparece como Uniforme no viewport.
- Importar modelo: o arquivo OBJ, STL, GLB ou GLTF importado é centralizado em X/Z, apoiado em Y = 0 e escalado para 2 unidades no maior lado, evitando modelos gigantes fora de vista.
- Snap: nas ferramentas Mover, Girar e Escalar, toque em Snap para arredondar o arraste para a grade, o ângulo ou o fator; o valor atual aparece no centro inferior do viewport.
- Campos de transformação: no painel Propriedades, aba Objeto, toque em um campo de Posição, Rotação ou Escala, digite o valor e confirme no teclado.
- Modo de seleção: no modo Selecionar com edição de malha, o botão Substituir/Somar/Subtrair alterna como cada toque ou caixa altera a seleção. Os comandos de seleção encadeada, expandir, encolher, loop e anel ficam no menu Editar.
- Edição proporcional: no modo Selecionar com malha, toque em Prop. e depois em R para ajustar o raio. O efeito vale para os próximos arrastes e valores exatos de Mover, Girar e Escalar.
- Sombreamento: no painel Objeto, escolha Plano, Automático ou Suave, ou use Alternar sombreamento no menu Objeto.
- Modificadores: no painel Modificadores, use as setas para reordenar, o quadrado para ativar/desativar, Aplicar este modificador para gravar na malha o resultado até aquele ponto da pilha, Aplicar todos para gravar tudo, copiar a pilha para outro objeto e salvar ou aplicar presets.
- Gizmo de navegação: toque em uma esfera para alinhar a vista àquele eixo; toque de novo na esfera oposta para ver o outro lado; arraste sobre o gizmo para orbitar.
- Seletor de cor: ajuste a roda (matiz e saturação), a barra de valor, o campo hexadecimal ou os canais RGB/HSV; a prévia muda no objeto em tempo real e Cancelar restaura a cor original.
- Painel lateral: arraste a alça à esquerda para redimensionar; solte perto do mínimo ou toque na alça para recolher; toque na aba PAINEL para reabrir.
- Luzes e câmera: use o menu Cena ou a aba Cena do painel para adicionar luzes, escolher o tipo, editar cor, intensidade, alcance, abertura, posição e direção, e controlar a câmera da cena.
- Mouse ou caneta: a roda aproxima ou afasta; arrastar com o botão direito orbita; arrastar com o botão do meio desloca.
- Outliner: a lista Cena mostra a hierarquia em árvore. Toque na seta para abrir ou fechar os filhos e toque e segure um objeto para abrir o menu de ações (selecionar, duplicar, ocultar, aplicar modificadores e apagar). Mover o pai move os filhos; mover o filho age só nele.
- Esculpir: toque no botão Esculpir da coluna esquerda ou escolha Esculpir no seletor de modo. Ajuste pincel, raio, força, direção, simetria X, Y e Z, máscara, topologia dinâmica e multirresolução no painel Escultura. Arraste um dedo ou caneta sobre a malha para esculpir; dois dedos giram, movem e aproximam a câmera.
- Pintura: toque no botão Pintura da coluna esquerda ou escolha Pintura no seletor de modo. Escolha o domínio Textura, Cantos ou Vértices, a ferramenta, a cor, o raio, a força e a dureza no painel Pintura, crie camadas e ajuste máscaras. Arraste um dedo ou caneta sobre a malha para pintar; dois dedos giram, movem e aproximam a câmera. O bake gera texturas de cor, normal, oclusão e luz a partir das UVs.
- Cortar com linha: toque em Cortar acima do viewport ou use Malha > Cortar com linha e arraste uma linha sobre o objeto ativo. As faces são divididas pelo plano que passa pela câmera e pela linha; a operação pode ser desfeita.
- UV: abra a aba UV no painel de propriedades, desdobre ou projete, empacote as ilhas e toque em Abrir editor para trabalhar no editor 2D sobre o viewport. Toque seleciona uma face ou ilha, arraste seleciona em caixa e dois dedos movem e aproximam; o modo Substituir, Somar ou Subtrair vale para o editor e para o viewport 3D. Exporte o layout em SVG ou PNG transparente pela mesma aba.

## Arquitetura

- `core/`: núcleo em C++20 (malha, operações, modificadores, cena, seleção, câmera, IO, JNI). Testável no host com `CALIGO_BUILD_TESTS=ON`.
- `app/`: Android em Kotlin com Jetpack Compose e OpenGL ES 3.2.

## Compilar

Pré-requisitos: JDK 17, Android SDK 34, NDK 26.1.10909125 e CMake 3.22.1.

```bash
# Testes do núcleo no host
cmake -S core -B build-host -DCALIGO_BUILD_TESTS=ON
cmake --build build-host -j
./build-host/caligo_tests

# APK debug
./gradlew :app:assembleDebug
```

O CI no GitHub Actions compila e publica a release `dev` a cada push na branch `main`.

## Assinatura

Builds de desenvolvimento usam `keystore/debug.keystore` para manter a mesma assinatura entre versões. A chave definitiva de produção será configurada por variáveis de ambiente (`CALIGO_KEYSTORE_PATH`, `CALIGO_KEYSTORE_PASSWORD`, `CALIGO_KEY_ALIAS`, `CALIGO_KEY_PASSWORD`).

## Licença

Software proprietário da Kizuri Studio. Consulte `LICENSE`. Fontes sob SIL Open Font License 1.1, em `app/src/main/assets/licenses/`.
