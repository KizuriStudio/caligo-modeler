# Roadmap do Caligo Modeler

Documento de trabalho da Kizuri Studio para levar o Caligo Modeler de modelador poligonal em consolidação a uma ferramenta capaz de produzir trabalhos no nível do Blender de computador, mantendo interface de área de trabalho em paisagem, uso local no Android e código próprio.

Este roadmap não é uma promessa de prazo. Cada bloco vira uma build de desenvolvimento publicada no canal `dev`, testada pelo usuário e só depois promovida a versão estável. A ordem pode mudar conforme o uso real mostrar o que mais trava a produção de modelos.

## Objetivo

Quem já sabe modelar no Blender deve conseguir abrir o Caligo Modeler, encontrar as mesmas etapas de trabalho e produzir um modelo completo sem precisar de um computador para terminar:

1. Bloquear a forma com primitivas, curvas e escultura.
2. Modelar com precisão: extrusão, bisel, loops, cortes, pontes, simetria, soldas e limpeza de topologia.
3. Usar modificadores não destrutivos e aplicar só quando quiser.
4. Desdobrar UVs, pintar texturas e montar materiais PBR.
5. Iluminar, enquadrar e renderizar.
6. Rigar, animar e exportar para outros programas.

O aplicativo não vai copiar interface nem código do Blender. As ferramentas terão nomes e fluxos familiares a quem vem do Blender, mas serão desenhadas para toque, mouse e teclado em tela de tablet, com atalhos equivalentes.

## Estado atual (base 1.7.0-dev, código 27)

### O que já existe

- Núcleo C++20 próprio com 1342 testes no host e ponte JNI para Kotlin.
- Renderização OpenGL ES 3.2 com câmera orbital, vistas prontas, grade, gizmo 3D próprio e seleção por toque ou caixa.
- Projetos salvos em arquivo próprio v8 com camadas UV, imagens, materiais completos, grafo de nós e camadas de pintura, presets de modificadores e leitura de arquivos v1 a v7, autosave protegido, desfazer e refazer com vários passos.
- Primitivas: cubo, esfera, cilindro, cone, toro, plano, círculo, grade e icossfera.
- Modos Objeto, Vértice, Aresta e Face.
- Modo Esculpir com pincéis Desenhar, Inflar, Suavizar, Puxar, Achatar, Pinçar, Torcer, Camada, Vinco, Dobrar, Esticar, Padrão e Máscara, simetria em X, Y e Z, pressão e inclinação de caneta, máscara com inverter e limpar, topologia dinâmica, multirresolução, anel do pincel, desfazer por pincelada guardando só os vértices alterados, remalhagem por voxels e subdivisão Catmull-Clark para escultura, com seleção por BVH, pincel localizado, atualização esparsa dos vértices e confirmação antes de operações pesadas.
- Fundação de dados da Fase 1: camadas por canto de face (UV, cor, material e normais), vários materiais por objeto com atribuição por face e textura de cor base, grupos de vértices, marcas de aresta (costura, viva, crease e peso de bisel), hierarquia pai e filho, coleções com visibilidade, malha avaliada em cache, renderizador PBR com cor por canto, emissivo, opacidade e texturas, orçamento de memória baseado no aparelho e seleção e edição com índices de 32 bits.
- Hierarquia no Outliner em árvore, com expandir, recolher e recuo por nível, duplicar e apagar subárvores, importação e exportação GLB/GLTF com nós vazios e transformações locais, e transformação de objeto por matriz própria no renderizador. A importação de OBJ, STL, GLB e GLTF cria um objeto raiz principal com o nome do arquivo e pendura todas as partes ou nós de topo abaixo dele; mover a raiz move o modelo inteiro, o pivô e o enquadramento usam coordenadas de mundo e descendentes, e a exportação OBJ e STL aplica a matriz completa da hierarquia.
- Viewport para malhas densas: acima de 200 mil faces o wireframe vira caixa delimitadora no modo Objeto e só a seleção nos modos de edição, sem limite de geometria; exportação de modelos em segundo plano; seleção por BVH em cache.
- Transformações com mover, girar, escalar, alças de eixo, valor exato, snap opcional e edição proporcional.
- Operações de malha: extrudar, extrudar individual, extrudar ao longo, inserir face, inserir região, inserir com profundidade, bisel com perfil, porcentagem e ângulo limite, girar perfil em eixo padrão ou personalizado, criar ponte entre faces e entre loops, Grid Fill, faca interativa, Knife Project, cortar com linha e por plano com preenchimento e escolha de lado, subdividir, loop cut com múltiplos cortes, loop na seleção, deslizar aresta ou vértice, transformar vértices (esfera, cisalhamento, achatamento, aleatorizar e suavizar), rasgar, dividir seleção, dividir por aresta, soldar, fundir por distância, remover degeneradas, mesclar, dissolver, duplicar, apagar, criar face, preencher buracos, poke faces, separar seleção, simetrizar em X, inflar ou encolher, triangular faces, suavizar vértices, solidificar, inverter e recalcular normais.
- Precisão de transformação e seleção: Cursor 3D como pivô e alvo de snap, pivôs alternativos, snap magnético em vértice, aresta, face, ponto médio, incremento e rotação, trava de eixo X, Y e Z no arraste, espelho de transformação, seleção por similaridade, contorno, não manifold, por lados e caminho mais curto, e ajuste dos últimos parâmetros da operação recente.
- Operações de objeto: aplicar transformação, redimensionar por dimensões, origem no centro da geometria, apoiar na grade, juntar objetos visíveis, separar partes soltas.
- UV: camadas múltiplas no projeto v6, costuras visíveis em vermelho no viewport, desdobramento por ângulo, conformal e mínimo esticamento, projeções cubo, cilindro, esfera e da vista, empacotamento com margem e rotação, costurar, soldar, densidade de texel, transformar, alinhar, distribuir, espelhar, editor 2D sobre o viewport com seleção sincronizada, sobreposição e esticamento e exportação de layout SVG e PNG.
- Materiais e pintura: mapas de cor base, normal, MR e oclusão por slot com forças ajustáveis, importação de imagens do aparelho, sete texturas procedurais, mapeamento UV, caixa, esfera, cilindro e objeto com escala, deslocamento e rotação, editor de materiais por nós com dez tipos e compilação de mapas de cor, MR, oclusão e normal, modos de visualização Sólido, Material e Render, modo Pintura com Pincel, Borracha, Conta-gotas, Preenchimento, Filtro e Projeção, pintura de textura e de vértice por canto ou compartilhada, camadas de pintura com opacidade, oito modos de mistura, visibilidade e máscara com inversão e força, bake de cor, normal tangente, oclusão e luz, projeto v8 com imagens, campos completos, grafo e camadas de pintura e exportação GLB com múltiplos materiais, UVs, PNG embutido, emissivo, opacidade, oclusão, normal e MR.
- Modificadores: Espelho, Array, Subdivisão Catmull-Clark com creases e níveis separados de Viewport e Render, Solidificar, Triangular, Bisel, Booleano (união, diferença, interseção, objeto ou coleção, tolerância, faces coplanares e resolvedor exato por aritmética racional em malhas pequenas com caminho tolerante em malhas densas), Deformar simples (torção, afunilamento, dobrar e esticar), Moldar em forma (esfera, cilindro com eixo e cubo), Deslocar (normais ou eixo, ruído, Voronoi ou cor de vértice, coordenadas de objeto, UV ou globais), Fundir (primeiro ou centro do grupo), Suavizar (todas as direções ou por eixo), Parafuso, Arame, Decimar, Encolher no alvo, Gaiola, Curva, Pele, Multirresolução e Remesh (voxels, blocos e suavização), com aplicação individual, cópia da pilha e presets.
- Cena com luzes de ponto, sol e spotlight, câmera da cena, até 8 luzes dinâmicas e exportação de PNG limpo em 1x, 2x e 4K.
- Importação de OBJ, STL, GLB e GLTF e exportação de OBJ, STL e GLB.
- Manual integrado com capítulos para iniciantes.
- Distribuição em dois canais: build `dev` assinada com chave de desenvolvimento e versão estável assinada com chave de produção pelo repositório `KizuriStudio/releases`.

### O que ainda falta para chegar ao nível Blender

- Divisão explícita de trabalho em threads no núcleo durante escultura e remoção de detalhe na topologia dinâmica.
- Modificadores mais usados em produção: Screw, Wireframe, Decimate, Remesh, Shrinkwrap, Lattice, Curve, Bend, Skin e Geometry Nodes.
- UV: seleção de vértices e arestas dentro do editor 2D, averiguar ilhas detalhado e UV de texto (não há primitiva de texto no app; curvas usam o modificador Curva preservando as UVs da malha).
- Viewport com modos de sombreamento, transparência, texturas, luz de estúdio e sobreposições configuráveis.
- Renderização PBR com ambiente, sombras, luz de área, profundidade de campo e controle de amostras.
- Armadura, pesos, pose, animação por quadros, linha do tempo, curvas de interpolação e exportação de animação.
- Curvas Bézier e NURBS, texto, superfícies, metaballs e operações de interseção mais robustas.
- Simulação de tecido, corpos moles, corpos rígidos, partículas, cabelo e fluidos.
- Nós de geometria, scripting e extensões.
- Camadas de cena, coleções, hierarquia de pais e filhos, instâncias e bibliotecas de assets.

## Fases

As fases estão na ordem recomendada de execução, mas itens de fases diferentes podem entrar juntos quando destravam um fluxo completo. Cada fase termina com testes no host, atualização do manual, build `dev` e validação no aparelho.

### Fase 1: Fundação de dados e renderização

Sem esta base, escultura, UV, texturas e animação ficam limitadas. É a fase mais técnica e menos visível, mas precisa vir antes ou junto das fases seguintes.

- Modelo de malha com camadas de atributos por canto de face: posição, normal, UV, cor, material, peso de grupo.
- Vários materiais por objeto com atribuição por face.
- Vértices de grupo para armadura e modificadores futuros.
- Arestas marcadas como costura, sharp, crease e bevel weight.
- Hierarquia de objetos com pai e filho, transformação local e mundial, coleções e visibilidade por coleção.
- Malha avaliada em cache para evitar recalcular modificadores a cada quadro.
- Renderizador com múltiplas texturas, cores por vértice e materiais PBR.
- Seleção e edição preparadas para malhas densas: índices de 32 bits, divisão de trabalho em threads e limites de memória explícitos.
- Formato de projeto versionado com migração automática de arquivos antigos.
- Testes de regressão para formato de arquivo, JNI e renderização.

Status: base implementada na versão 1.3.0-dev (código 18), ampliada na 1.4.0-dev (código 19) e mantida na 1.5.0-dev (código 20), com testes de regressão no host para camadas de atributos, materiais, grupos, marcas de aresta, hierarquia, coleções, cache, orçamento de memória, projeto v4 e v5, migração v1 a v3 e escultura com patches esparsos.

### Fase 2: Escultura digital

Foco em formas orgânicas, criaturas, roupas, terrenos e detalhes que não saem bem de primitivas.

- Modo Esculpir separado, com cursor de pincel projetado na superfície.
- Pincéis iniciais: Desenhar, Inflar, Suavizar, Puxar (Grab), Achatar, Pinçar, Torcer e Camada (Clay).
- Raio, força, direção (adicionar ou subtrair) e simetria em X, Y ou Z.
- Suporte a pressão e inclinação de caneta quando o Android fornecer esses dados.
- Máscara de escultura para proteger áreas e inverter máscara.
- Remalhagem por voxels com tamanho de voxel ajustável e preservação de UVs quando possível.
- Topologia dinâmica para adicionar e remover detalhe durante a escultura.
- Multiresolução com níveis de subdivisão esculpíveis e troca de nível sem perder detalhe.
- Pincéis de detalhe: vincos, dobras, estica e padrões.
- Desfazer por pincelada com memória controlada.
- Exportação da malha esculpida para as demais ferramentas sem travar em malhas densas.

Status: implementada na versão 1.4.0-dev (código 19), com pincéis de detalhe, simetria X, Y e Z, pressão e inclinação de caneta, máscara, topologia dinâmica, multirresolução, desfazer por delta de vértices, exportação fora da thread da interface e viewport com LOD de wireframe em malhas densas. A divisão explícita de trabalho em threads no núcleo e a remoção de detalhe na topologia dinâmica ficam para uma leva de desempenho posterior. Testes de regressão no host cobrem simetria Z, pressão, máscara, topologia dinâmica, multirresolução, desfazer e refazer por delta, hierarquia GLB e GLTF com múltiplas primitivas e LOD denso.

Critério de aceite: esculpir uma cabeça ou criatura simples com dezenas de milhões de operações de pincel acumuladas sem travar, trocar de nível de multiresolução e continuar modelando e exportando.

### Fase 3: Modelagem avançada e precisão

- Faca (Knife): cortar interativamente sobre as faces, com snap em vértice, aresta e ponto médio.
- Knife Project: projetar um contorno sobre a malha vista de cima ou de frente.
- Bisect com preenchimento da parte cortada e escolha de qual lado manter.
- Deslizar aresta (Edge Slide) e deslizar vértice (Vertex Slide) com fator numérico.
- Loop cut com múltiplos cortes, deslizamento e corte em anel.
- Inserir face individual e inserir região com profundidade.
- Grid Fill para fechar buracos com quads alinhados.
- Bridge de loops de aresta e de faces, com segmentos e torção.
- Extrudar ao longo de eixo, de coordenada ou de outra aresta, além da normal.
- Spin com duplicação, fusão e eixo personalizado.
- Perfis de bisel: largura, segmentos, perfil customizado, percentual e ângulo limite.
- Operações de vértice: To Sphere, Shear, Flatten, Randomize, Smooth com eixo e fator.
- Rip, Rip Fill, Split, Split por aresta e separação por seleção.
- Soldar no centro, soldar por distância com seleção, remover duplicadas e remover degeneradas.
- Marcar e limpar costuras, sharp, crease e bevel weight.
- Seleção por similaridade: faces pelo número de lados, normais parecidas, comprimento de aresta, área, ângulo.
- Seleção de contorno, não manifold, por lado e caminho mais curto.
- Cursor 3D como pivô de transformação, rotação e snap.
- Snap magnético em vértice, aresta, face, ponto médio, incremento e alinhamento de rotação.
- Trava de eixo para X, Y e Z durante arraste e transformação com espelho de eixo.
- Histórico de operações com ajuste dos últimos parâmetros.

Status: implementada na versão 1.5.0-dev (código 20), com aba Precisão no painel lateral para cursor 3D, pivôs, snap magnético, trava de eixo, espelho, bisect e ajuste da última operação; faca interativa com pontos no viewport; diálogos para as operações do menu Malha; e testes de regressão no host cobrindo as operações, transformações espelhadas, histórico, faca e JSON da cena. A marcação e limpeza de costura, sharp, crease e peso de bisel continua acessível no modo Aresta.

Critério de aceite: modelar uma peça mecânica detalhada com painéis, parafusos, furos, chanfros e simetria sem precisar de atalhos externos.

### Fase 4: Modificadores de produção

Status: concluída na versão 1.6.2-dev (código 23), sobre a base da 1.6.0-dev (código 21) e da correção de hierarquia na importação da 1.6.1-dev (código 22), com Simple Deform completo (torção, afunilamento, dobrar e esticar), Screw, Wireframe, Decimate por colapso e planar com limite de triângulos, Remesh (voxels, blocos e suavização), Shrinkwrap (superfície, vértice mais próximo e normal), Lattice, Curve, Displace com ruído, Voronoi e cor de vértice em coordenadas de objeto, UV ou globais, Cast com eixo do cilindro, Smooth por eixo, Weld com modo, Skin, Subdivision com creases, cantos mantidos e níveis separados de Viewport e Render, Multiresolução por subdivisão, Booleano com coleção, tolerância, faces coplanares e resolvedor exato por aritmética racional em malhas pequenas com caminho tolerante em malhas densas, aplicação individual da pilha, cópia entre objetos e presets no projeto v5, com testes de regressão no host. O pivô do modo Objeto passou a ficar no centro da geometria avaliada em mundo, preservando Cursor 3D e Origem do objeto.

- Simple Deform completo com Twist, Bend, Taper e Stretch em qualquer eixo.
- Screw para perfis torneados.
- Wireframe para transformar arestas em geometria.
- Decimate por colapso e por planar, com razão e limite de triangulação.
- Remesh por voxels, blocos e suavização.
- Shrinkwrap com projeção em superfície, alvo e deslocamento.
- Lattice para deformação por gaiola.
- Curve para seguir caminho de curva.
- Displace com textura procedural ou imagem e coordenadas UV, objeto ou global.
- Cast com modo e eixo.
- Smooth com repetições e eixo.
- Weld com distância e modo.
- Skin para gerar volume a partir de arestas e vértices.
- Subdivision Surface com creases, suporte a nível de visualização e renderização, e opção de manter cantos.
- Multi-resolução como modificador dedicado de escultura.
- Booleano com resolvedor exato e tolerância, suporte a coleções e tratamento de faces coplanares.
- Pilha de modificadores com reordenação, ativação individual, presets salvos e cópia entre objetos.

Critério de aceite: montar um objeto complexo só com modificadores não destrutivos, reordenar a pilha e aplicar sob demanda.

### Fase 5: UV

- Camadas de UV múltiplas por objeto.
- Marcação de costuras no modo Aresta e visualização no viewport.
- Desdobramento automático por ângulo, conformal e mínimo esticamento.
- Projeções prontas: cubo, cilindro, esfera e câmera (project from view).
- Editor de UV em área própria: seleção de ilhas, vértices, arestas e faces, mover, girar, escalar, alinhar e distribuir.
- Empacotamento de ilhas com margem e rotação permitida.
- Costurar, soldar e averiguar ilhas.
- Densidade de texel e cópia de tamanho entre ilhas.
- Visualização de esticamento e sobreposição.
- Exportação de arquivo de layout UV para usar em outros programas.
- Sincronização entre seleção do viewport 3D e do editor de UV.
- UV para curvas e texto gerados.

Critério de aceite: desdobrar um modelo orgânico e uma peça mecânica, empacotar as ilhas e exportar o layout prontos para pintura.

Status: concluída na versão 1.7.0-dev (código 26), sobre a primeira parte da 1.7.0-dev (código 24), com camadas UV no projeto v6, costuras marcadas por seleção e por ângulo com visualização vermelha no viewport, desdobramento por ângulo, conformal e mínimo esticamento, projeções cubo, cilindro, esfera e da vista, empacotamento com margem e rotação, costurar e soldar, densidade de texel e cópia entre ilhas, transformar, alinhar, distribuir e espelhar, editor 2D sobre o viewport com seleção sincronizada, visualização de esticamento e sobreposição, exportação de layout em SVG e PNG e testes de regressão no host. A seleção de vértices e arestas no editor 2D e o averiguar ilhas detalhado ficam anotados como pendências conhecidas; não existe primitiva de texto no aplicativo e o modificador Curva preserva as UVs da malha de entrada.

### Fase 6: Materiais, texturas e pintura

- Múltiplos slots de material por objeto e atribuição por face.
- Material PBR com cor base, metalicidade, rugosidade, normal, emissão, oclusão e transparência.
- Importação de imagens de textura do armazenamento do aparelho com cópia para o projeto.
- Texturas procedurais: ruído, Voronoi, onda, tabuleiro, gradiente, musgrave e ruído fractal.
- Mapeamento de textura por UV, caixa, esfera, cilindro e coordenadas de objeto.
- Editor de materiais por nós: Saída, Principled BSDF, Imagem, UV Map, Mapping, Mix de cor, Rampa de cor, Math, Bump e Normal Map.
- Modos de pintura de textura: pincel, borracha, conta-gotas, preenchimento e filtro de cor.
- Pintura de vértice com cores por canto ou por vértice.
- Projeção de textura em pincel e máscaras de pintura.
- Camadas de textura com mistura básica.
- Forno de texturas (bake) para luz, normal, oclusão e cor em malhas com UV.
- Visualização no viewport em modo Material e Renderizado.

Critério de aceite: aplicar madeira procedural, pintar detalhes à mão em um casco, usar normal map e exportar o GLB com texturas embutidas.

Status: concluída na versão 1.7.0-dev (código 27), em três partes: mapas de cor base, normal, MR e oclusão por slot com forças de normal e oclusão, importação de imagens do aparelho com cópia para o projeto em formato RGBA cru, sete texturas procedurais, mapeamento UV, caixa, esfera, cilindro e objeto com escala, deslocamento e rotação, editor de materiais por nós com dez tipos e compilação de mapas de cor, MR, oclusão e normal, modos de visualização Sólido, Material e Render, modo Pintura com ferramentas Pincel, Borracha, Conta-gotas, Preenchimento, Filtro e Projeção, pintura em textura e em cor de vértice por canto ou compartilhada, camadas de pintura com opacidade, oito modos de mistura, visibilidade, reordenação, renomeação e máscara com inversão e força, prévia ao vivo, bake de cor, normal tangente, oclusão por raios e luz das luzes da cena em 256, 512, 1024 ou 2048 pixels, projeto v8 com imagens, campos completos dos slots, forças, mapeamento, nós, links e camadas de pintura, leitura retrocompatível de v1 a v7, exportação GLB com múltiplos materiais, UVs, cores por canto, PNG embutido, emissivo, opacidade, oclusão, normal e MR, e testes de regressão no host.

Correções na 1.7.0-dev (código 27): colapso e expansão do Outliner corrigidos (filhos de nó colapsado não aparecem mais no nível 0), hierarquia preservada ao deletar objeto pai (filhos mantêm o pai avô e o transform mundial, não mudam de tamanho), propriedades de material e textura carregam corretamente após importação GLB/GLTF, cores do viewport estáveis em qualquer ângulo de câmera (luzes padrão reduzidas, ambiente e tomemapping ajustados), suporte a extensões glTF: KHR_texture_transform, KHR_materials_unlit, KHR_materials_pbrSpecularGlossiness e KHR_lights_punctual.

### Fase 7: Viewport, câmera e renderização

- Modos de sombreamento do viewport: Arame, Sólido, Material, Renderizado.
- Sobreposições configuráveis: grade, eixos, gizmo, contornos, estatísticas, marcadores de luz e câmera.
- Iluminação de estúdio (matcap ou HDRI leve) e ambiente HDRI importado pelo usuário.
- Luz de área (retângulo, disco, cápsula) além de ponto, sol e spot.
- Sombras suaves, oclusão de ambiente, reflexos por ambiente e transparência.
- Renderizador fora da tela com controle de amostragem, resolução, exposição, gamma e fundo transparente.
- Profundidade de campo e desfoque de movimento opcional.
- Câmeras múltiplas, câmera ativa, campos de visão e travas de câmera.
- Exportação PNG, JPEG e sequência de quadros.
- Histograma simples e comparação antes e depois.
- Presets de renderização por qualidade e uso.

Critério de aceite: renderizar uma cena com três luzes de área, HDRI, materiais PBR e profundidade de campo em resolução 4K.

### Fase 8: Curvas, texto e superfícies — em implementação na 1.9.0-dev

- Objetos de curva Bézier com pontos de controle, alças, fechamento e resolução, visualização no viewport e persistência.
- Edição de curva em modo próprio: vértice, alça, segmento e extrusão.
- Curvas como caminho de modificador Curve e como perfil de bisel.
- Texto 3D por traços editável e redimensionável, com reconstrução imediata da geometria e persistência.
- Conversão de curva em malha e modo Arame visível na barra do viewport.
- Superfícies NURBS básicas e conversão para malha.
- Metaballs como alternativa para formas orgânicas de bloqueio.
- Operações de junção e corte adaptadas para curvas.

Critério de aceite: criar um logotipo em texto 3D com bisel e uma tubulação seguindo curvas e convertê-los em malha para continuar o trabalho.

### Fase 9: Armadura, rigging e animação — concluída na 1.9.0-dev

- Armadura persistente com osso raiz, criação e extrusão de ossos filhos conectados, hierarquia, seleção por viewport, transformação e visualização.
- Modos Armadura e Pose, vinculação de malha, grupos de peso automáticos por proximidade e deformação com rotação, posição e escala.
- Quadros-chave por osso, interpolação, linha do tempo básica, persistência binária/JSON, undo/redo e controles funcionais na interface.
- Grupos de vértice e pesos automáticos, pintura de peso e normalização.
- Modo Pose com rotação, translação, escala e limites de osso.
- Restrições básicas: cópia de rotação, olhar para, limite e seguir caminho.
- Inserção de quadros-chave para transformação, câmera, luz e propriedades de material.
- Linha do tempo com reprodução, loop, início e fim, quadros por segundo e linha do tempo de câmera.
- Dope Sheet e Editor de Curvas com interpolação linear, Bézier, constante e facilidade.
- Ações e marcadores de tempo.
- Animação de objetos, câmeras, luzes e materiais.
- Exportação de animação para glTF e sequência de quadros renderizados.

Critério de aceite: rigar um robô simples, animar uma caminhada curta com câmera em movimento e exportar o GLB animado.

### Fase 10: Simulação e efeitos

Esta fase é a mais pesada computacionalmente. Será feita depois que a base de modelagem, materiais, animação e renderização estiver sólida, com simuladores próprios ou algoritmos originais e opções de baixo consumo.

- Corpos rígidos com colisão, gravidade e restrições.
- Tecido com colisão, rigidez, massa e fixação por grupo de vértices.
- Corpos moles e deformação por pressão.
- Partículas para poeira, faíscas, grama e cabelo simples.
- Fluidos por voxels em baixa resolução.
- Forças: vento, turbulência, vórtice e campo de força.
- Cache de simulação e reprodução quadro a quadro.

Critério de aceite: simular um tecido caindo sobre um objeto e uma bola quicando com cache reproduzível.

### Fase 11: Geometria procedural e scripting

- Editor de nós de geometria com malha de entrada, primitivas, instâncias em pontos e linha, junção, distribuição em superfície, seleção por atributo e escrita de atributos.
- Campos simples para controlar densidade, escala e rotação.
- Presets de dispersão: pedras, vegetação, parafusos em superfície e detalhes repetidos.
- API de script embutida em linguagem leve para automatizar tarefas repetitivas, criar lotes e gerar variações.
- Sistema de extensões locais com instalação por arquivo e permissões explícitas.
- Importação e exportação de cenas de exemplo para aprender.

Critério de aceite: espalhar pedras em um terreno com variação de escala e rotação por nós, e automatizar a criação de uma fileira de colunas por script.

### Fase 12: Exportação e interoperabilidade

- Exportação e importação de FBX com malhas, materiais, luzes, câmeras e animação básica.
- glTF com texturas embutidas, UVs, animações, câmeras e luzes.
- Importação e exportação de OBJ com grupos, materiais e UVs.
- Exportação de STL binário e ASCII com escala.
- Exportação de USD simples ou outro formato aberto conforme demanda.
- Exportação de layout UV e de imagens de textura em lote.
- Impressão 3D: verificação de malha fechada, escala em milímetros, orientação e geração de suportes simples.
- Integração com o gerenciador de arquivos do Android e compartilhamento direto.

Critério de aceite: exportar ida e volta um modelo com UVs, texturas, armadura e animação sem perda relevante.

### Fase 13: Experiência de área de trabalho no Android

- Áreas de trabalho (workspaces) trocáveis: Modelagem, Escultura, UV, Materiais, Animação e Renderização.
- Divisão do viewport em múltiplas vistas com câmeras independentes.
- Atalhos de teclado físico e mouse com botões configuráveis, além dos gestos de toque.
- Barra de espaço de busca de operações, como no Blender, para achar ferramenta pelo nome.
- Paleta de comandos recentes e favoritos.
- Menus de contexto no botão direito do mouse ou toque longo.
- Configurações de tema, tamanho de interface, sensibilidade de toque e cursor.
- Layouts salvos por projeto.
- Acessibilidade: contraste, tamanho de texto, navegação por teclado e descrições de ícones.

Critério de aceite: alternar entre Modelagem e UV mantendo seleção, usar mouse e teclado sem tocar na tela para as tarefas principais e salvar um layout de trabalho.

### Fase 14: Desempenho, confiabilidade e qualidade

- Perfilamento de malhas densas e otimização de cópias no núcleo C++.
- Tarefas longas em segundo plano com progresso e cancelamento: remalhagem, decimate, booleano, desdobramento UV, bake e importação.
- Limites de memória configuráveis e avisos antes de operações que podem exceder o aparelho.
- Recuperação de falhas e autosave em pontos seguros.
- Testes de regressão para todas as operações do núcleo, importação e exportação.
- Cenas de teste públicas com contagem de vértices, triângulos e tempo esperado.
- Verificações de malha: geometrias duplicadas, não manifold, normais inconsistentes e faces degeneradas.
- Manual completo atualizado a cada fase, com exemplos passo a passo.
- Projetos de exemplo prontos: capacete, criatura esculpida, interior, robô rigado e cena com materiais.

Critério de aceite: abrir, editar, desfazer e exportar cenas de teste pesadas sem fechar o aplicativo e com tempo previsível.

## Ordem de entrega sugerida

As versões abaixo são marcos internos, não datas. Cada uma vira build dev e só é promovida a estável depois de aprovada.

| Marco | Conteúdo principal | Resultado para quem modela |
| --- | --- | --- |
| 1.2 e 1.4 | Fase 1 (base de atributos, materiais por face e renderizador) e Fase 2 (escultura, remalhagem e multiresolução) | Formas orgânicas e detalhe esculpido direto no aplicativo |
| 1.5 | Fase 3 (modelagem avançada e precisão) | Peças mecânicas e topologia limpa com ferramentas familiares do Blender |
| 1.6 | Fase 4 (modificadores de produção) | Fluxo não destrutivo de verdade |
| 1.7 | Fase 5 (UV) e Fase 6 (materiais, texturas e pintura) | Modelos com acabamento, cor, textura e normal map |
| 1.8 | Fase 7 (viewport e renderização) | Apresentação e render final com qualidade |
| 1.9 | Fase 8 (curvas, texto e superfícies) e Fase 9 (armadura e animação) | Logotipos, tubulações, personagens e robôs animados |
| 2.0 | Fases 10 a 14 (simulação, nós e scripting, interoperabilidade, experiência de trabalho e maturidade) | Efeitos, geometria procedural, automação e base sólida para produção |

## Dependências técnicas principais

1. **Atributos de malha e materiais por face**: sem eles não há UV, pintura, textura, armadura ou exportação completa.
2. **Renderizador com texturas e shaders**: sem ele o trabalho fica limitado a cores sólidas.
3. **Aceleração espacial e remalhagem**: necessárias para escultura e para operações robustas em malhas densas.
4. **Núcleo de curva e osso**: necessários para animação, texto e modificadores de caminho.
5. **Sistema de áreas de trabalho**: necessário para UV, nós, animação e pintura sem espremer tudo no viewport atual.
6. **Testes automatizados e cenas de referência**: cada fase precisa de critério objetivo de sucesso.

## Riscos e decisões

- **OpenGL ES 3.2**: não tem todos os recursos de computação e geometria de GPUs de computador. O renderizador e os simuladores precisam ser desenhados para essa API, com caminhos alternativos em CPU quando necessário.
- **Memória e índices**: malhas muito densas exigem índices de 32 bits, cuidado com alocações duplicadas e limites explícitos. O usuário não quer limitar por aparelho fraco, então o aplicativo deve tentar a operação e explicar com clareza quando um limite físico for atingido.
- **Código próprio**: nenhuma biblioteca ou trecho GPL do Blender será incorporado. Algoritmos conhecidos serão implementados de forma original e testada.
- **Escopo**: paridade total com o Blender é um alvo de longo prazo. O foco de cada marco é fechar um fluxo completo de produção, não acumular botões soltos.
- **Compatibilidade de arquivos**: o formato de projeto precisa versionar e migrar arquivos antigos para não perder trabalho de builds anteriores.
- **Distribuição**: builds dev continuam no canal `dev` do repositório de código privado; versões estáveis continuam sendo publicadas apenas pelo repositório `KizuriStudio/releases` depois de aprovação do usuário.

## Definição de pronto para o objetivo final

O objetivo pode ser considerado alcançado quando for possível, só com o Caligo Modeler em um Android com mouse e teclado:

1. Esculpir um personagem ou criatura com dezenas de milhares de detalhes e topologia utilizável.
2. Modelar uma peça mecânica com centenas de partes, painéis, parafusos e chanfros.
3. Fazer UV, texturas pintadas e materiais PBR.
4. Rigar, animar e renderizar uma cena completa.
5. Exportar para glTF, FBX, OBJ e STL mantendo materiais, UVs e animação.
6. Abrir o projeto em outro computador e continuar o trabalho sem retrabalho grosseiro.

Enquanto esses seis pontos não estiverem atendidos, o roadmap continua ativo.
