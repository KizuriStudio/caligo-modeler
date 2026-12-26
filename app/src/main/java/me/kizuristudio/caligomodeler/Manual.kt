package me.kizuristudio.caligomodeler

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties

sealed class ManualBlock {
    data class Paragraph(val text: String) : ManualBlock()
    data class Steps(val title: String? = null, val items: List<String>) : ManualBlock()
    data class Bullets(val items: List<String>) : ManualBlock()
    data class Note(val text: String) : ManualBlock()
    data class Shortcut(val rows: List<Pair<String, String>>) : ManualBlock()
}

data class ManualChapter(
    val title: String,
    val summary: String,
    val blocks: List<ManualBlock>
)

private fun paragraph(text: String) = ManualBlock.Paragraph(text)
private fun steps(vararg items: String) = ManualBlock.Steps(items = items.toList())
private fun titledSteps(title: String, vararg items: String) = ManualBlock.Steps(title = title, items = items.toList())
private fun bullets(vararg items: String) = ManualBlock.Bullets(items = items.toList())
private fun note(text: String) = ManualBlock.Note(text)
private fun shortcut(vararg rows: Pair<String, String>) = ManualBlock.Shortcut(rows = rows.toList())

val MANUAL_CHAPTERS: List<ManualChapter> = listOf(
    ManualChapter(
        title = "Primeiros passos",
        summary = "O que é o Caligo Modeler e como dar os primeiros passos.",
        blocks = listOf(
            paragraph(
                "O Caligo Modeler é um modelador 3D poligonal para Android, feito para trabalhar em modo paisagem com a lógica de um modelador de computador: você cria primitivas, edita vértices, arestas e faces, aplica modificadores, ilumina a cena e exporta o resultado."
            ),
            paragraph(
                "Ao abrir o aplicativo, a cena começa com um cubo. O projeto fica no aparelho e o trabalho não salvo é gravado automaticamente com segurança. Você pode fechar o aplicativo e continuar depois."
            ),
            titledSteps(
                "Seu primeiro contato em cinco passos",
                "Gire a cena arrastando um dedo fora do gizmo e aproxime com dois dedos para enxergar o cubo por todos os lados.",
                "Toque em um objeto para selecioná-lo. Escolha acima do viewport se vai editar o objeto inteiro ou vértices, arestas e faces.",
                "Escolha Mover, Girar ou Escalar na coluna à esquerda e arraste uma alça colorida do gizmo.",
                "Use o menu Adicionar para criar outras primitivas: cubo, esfera, cilindro, cone, toro, plano, círculo, grade e icossfera. O menu Malha extruda, insere, corta, infla, triangula, simetriza e bisela.",
                "Salve em Arquivo > Salvar. O projeto aparece na aba Arquivo do painel e pode ser reaberto quando quiser."
            ),
            note(
                "Se você nunca modelou em 3D, faça o capítulo Primeiro modelo passo a passo antes de explorar todas as ferramentas. Ele mostra um fluxo completo do cubo até a exportação."
            )
        )
    ),
    ManualChapter(
        title = "Conhecendo a tela",
        summary = "Menus, ferramentas, viewport, painel lateral e barra de status.",
        blocks = listOf(
            bullets(
                "Barra de menus no topo: Arquivo, Editar, Visualizar, Adicionar, Malha, Objeto, Cena e Ajuda.",
                "Coluna de ferramentas à esquerda do viewport: Pintura, Esculpir, Selecionar, Mover, Girar, Escalar, caixa de seleção, loop cut e edição proporcional.",
                "Viewport central: é a área 3D onde você vê, seleciona e manipula a cena. No topo ficam o seletor de modo e as opções da ferramenta ativa.",
                "Canto superior direito do viewport: gizmo de navegação com os eixos X, Y e Z e botões redondos de aproximar, afastar, enquadrar tudo, enquadrar seleção e alternar perspectiva e ortográfica.",
                "Painel direito: lista Cena (Outliner) na parte de cima e Propriedades na parte de baixo, com abas Objeto, Modificadores, Cena, UV, Precisão e Arquivo. O Outliner mostra a hierarquia em árvore, com setas para abrir e fechar os filhos e recuo por nível. Arraste a divisória para redimensionar ou recolher o painel.",
                "Barra de status inferior: dica da ferramenta ativa, contagem de vértices, arestas, faces e triângulos e a versão instalada."
            ),
            paragraph(
                "As contagens no canto inferior esquerdo do viewport mostram V de vértices, A de arestas, F de faces e T de triângulos. Elas ajudam a perceber o peso da malha antes de subdividir ou importar arquivos grandes."
            )
        )
    ),
    ManualChapter(
        title = "Câmera e navegação",
        summary = "Orbitar, deslocar, aproximar e usar as vistas prontas.",
        blocks = listOf(
            bullets(
                "Um dedo fora do gizmo: orbita a câmera ao redor do ponto de foco.",
                "Dois dedos: deslocam a vista e pinçam para aproximar ou afastar.",
                "Toque em uma bolinha X, Y ou Z do gizmo de navegação para alinhar a vista àquele eixo. Toque na bolinha oposta para ver o outro lado. Arraste sobre o gizmo para orbitar.",
                "Botões redondos abaixo do gizmo: aproximar, afastar, enquadrar tudo, enquadrar seleção e alternar entre perspectiva e ortográfica.",
                "Menu Visualizar: vistas Perspectiva, Topo, Frente, Costas, Lado direito, Lado esquerdo e Base, além de enquadrar tudo, enquadrar seleção e controlar a câmera da cena."
            ),
            paragraph(
                "Enquadrar tudo é útil quando um modelo importado parece pequeno ou fora da tela. Enquadrar seleção aproxima apenas o objeto ou os elementos selecionados."
            ),
            note(
                "A câmera da cena é diferente da câmera de visualização. Use Visualizar > Usar vista atual como câmera para guardar o ângulo bonito e Visualizar > Ir para câmera da cena para voltar a ele quando quiser."
            )
        )
    ),
    ManualChapter(
        title = "Seleção",
        summary = "Modos de seleção, caixa, operações de seleção e atalhos do menu Editar.",
        blocks = listOf(
            paragraph(
                "Acima do viewport fica o seletor de modo: Objeto, Vértice, Aresta e Face. No modo Objeto você move a peça inteira. Nos modos de malha você edita partes do objeto ativo."
            ),
            bullets(
                "Com a ferramenta Selecionar, toque em um elemento para selecioná-lo.",
                "Ative Caixa na coluna de ferramentas para arrastar um retângulo e marcar vários elementos de uma vez.",
                "O botão Substituir, Somar ou Subtrair define se cada toque ou caixa troca, adiciona ou remove da seleção.",
                "Menu Editar: Selecionar tudo, Limpar seleção, Inverter seleção, Selecionar encadeado, Expandir seleção, Encolher seleção, Loop de arestas e Anel de arestas.",
                "Na lista Cena, toque em um objeto para ativá-lo. Toque na seta para abrir ou fechar os filhos e toque e segure o objeto para abrir o menu de contexto com duplicar, ocultar, aplicar modificadores e apagar."
            ),
            paragraph(
                "Selecionar encadeado pega todos os elementos conectados ao que está selecionado. Expandir e encolher crescem ou diminuem a seleção pelos vizinhos. Loop e anel de arestas funcionam no modo Aresta e ajudam a marcar faixas inteiras de uma malha."
            )
        )
    ),
    ManualChapter(
        title = "Transformar",
        summary = "Mover, girar, escalar, gizmo, snap, valor exato e edição proporcional.",
        blocks = listOf(
            bullets(
                "Escolha Mover, Girar ou Escalar na coluna à esquerda e arraste uma alça colorida do gizmo para trabalhar em um eixo só.",
                "As cores seguem o padrão dos modeladores: vermelho para X, verde para Y e azul para Z.",
                "O cubo branco no centro do Escalar aumenta ou reduz tudo proporcionalmente, em todos os eixos.",
                "O círculo central do Mover desloca no plano da tela e o anel externo do Girar gira livre.",
                "O botão Valor abre a entrada numérica exata para a operação atual.",
                "Snap arredonda o arraste para grade de 0,25, giro de 15 graus e escala de 0,1. O valor atual aparece no centro inferior do viewport.",
                "Na aba Precisão do painel lateral, o Snap magnético tem alvos separados para vértice, aresta, face, meio, incremento e rotação, com ajuste do incremento e do passo de giro.",
                "Ainda na aba Precisão ficam a trava de eixo X, Y ou Z para o arraste, o espelho de transformação em X, Y ou Z, o pivô de rotação e escala e o Cursor 3D.",
                "No modo Objeto, o pivô padrão é o centro da caixa delimitadora da malha avaliada em mundo, então giros e escalas mantêm a geometria no lugar. Origem do objeto usa o ponto base do objeto e Cursor 3D usa o ponto marcado.",
                "No modo de edição, o pivô Mediana usa o centro dos vértices selecionados; Ativo, o último vértice selecionado; Caixa, o centro da caixa dos selecionados.",
                "O Cursor 3D pode ser digitado em X, Y e Z ou capturado no viewport pelo botão Capturar cursor. Com ele como pivô, giros e escalas acontecem ao redor do ponto marcado."
            ),
            paragraph(
                "No painel Objeto, os campos de Posição, Rotação (em graus) e Escala também podem ser digitados diretamente. Use isso quando precisar de um número exato."
            ),
            paragraph(
                "A seção Ajustar última operação, na aba Precisão, mostra controles numéricos para refazer a operação recente com outro valor, como distância da extrusão, largura e perfil do bisel, ângulo do giro, segmentos da ponte, fator do deslize ou parâmetros do rasgo."
            ),
            paragraph(
                "Com hierarquia, mover, girar ou escalar o objeto pai move todos os filhos juntos. Selecionar um filho no Outliner e transformar age só naquele filho, mantendo a transformação local em relação ao pai."
            ),
            paragraph(
                "Com Prop. ativo no modo Selecionar, Mover, Girar e Escalar puxam os vértices vizinhos com queda suave. O botão R ajusta o raio de influência. A edição proporcional é ótima para curvar superfícies e arredondar formas."
            ),
            note(
                "O gizmo só aparece nas ferramentas Mover, Girar e Escalar, com um objeto visível selecionado. Se ele sumir, confira a ferramenta ativa e a seleção."
            )
        )
    ),
    ManualChapter(
        title = "Modelagem de malha",
        summary = "Todas as operações do menu Malha explicadas em linguagem simples.",
        blocks = listOf(
            paragraph(
                "As operações de malha trabalham sobre o objeto ativo e os elementos selecionados no modo correspondente. Quase tudo pode ser desfeito em Editar > Desfazer."
            ),
            titledSteps(
                "Operações principais",
                "Extrudar: empurra faces ou arestas selecionadas ao longo da normal, criando volume novo.",
                "Extrudar individual: cada face selecionada sobe na própria normal, separada das vizinhas.",
                "Inserir face: cria um anel interno nas faces selecionadas, útil para dar bordas e painéis.",
                "Inserir região: cria um anel apenas na borda externa da seleção de faces.",
                "Bisel: chanfra as arestas selecionadas no modo Aresta, a borda das faces no modo Face ou a malha inteira quando não há seleção. Tem largura, de 1 a 8 segmentos, perfil de -1 a 1, porcentagem de largura relativa e ângulo limite para incluir só arestas acima do ângulo.",
                "Girar perfil: revolve a seleção ao redor de X, Y ou Z em um ângulo e número de passos, criando formas como taças, vasos e colunas. A versão de eixo personalizado aceita um vetor qualquer, duplicar o perfil original e fechar os extremos.",
                "Criar face: fecha um contorno de vértices ou arestas selecionados com uma face nova, útil para tampar buracos.",
                "Extrudar ao longo e Extrudar ao longo individual: movem as faces por um vetor em X, Y ou Z, somando ainda um deslocamento na própria normal.",
                "Inserir com profundidade: cria o anel interno e afunda ou levanta o miolo, com opção de região.",
                "Criar ponte entre faces e Criar ponte entre loops: ligam duas faces ou dois loops abertos com segmentos intermediários e opção de torcer o alinhamento.",
                "Grid Fill: preenche um contorno fechado de arestas com uma grade de quads.",
                "Cortar com linha: arraste uma linha sobre o objeto ativo para dividir as faces pelo plano que passa pela câmera e pela linha. O painel Precisão escolhe se o corte é preenchido e qual lado permanece.",
                "Cortar por plano: corta a malha por um plano definido por um ponto e um vetor normal digitados, com as mesmas opções de preenchimento e lado mantido.",
                "Faca: ative Faca no menu Malha ou no topo do viewport e toque na malha para marcar pontos do corte. Os pontos grudam nos alvos magnéticos ativos. Use Concluir para aplicar ou Cancelar para descartar; dois dedos continuam girando e movendo a câmera.",
                "Knife Project: escolha outro objeto visível como cortador e projeta o contorno dele sobre a malha ativa.",
                "Subdividir: divide as faces selecionadas em partes menores para suavizar ou detalhar.",
                "Loop cut: toque em uma aresta para inserir um corte paralelo ao redor da malha. Loop cut na aresta aceita vários cortes, deslize numérico e seleção do anel.",
                "Deslizar aresta ou vértice: move a seleção ao longo das arestas vizinhas por um fator numérico.",
                "Transformar vértices: aplica Esfera, Cisalhamento, Achatamento, Aleatorizar ou Suavizar à seleção, escolhendo eixo e fator.",
                "Rasgar: abre a seleção ao longo das arestas ou vértices, afasta as bordas em X, Y ou Z e pode preencher o rasgo.",
                "Dividir seleção e Dividir por aresta: separam a seleção em geometria própria ou dividem a malha ao longo da aresta escolhida.",
                "Soldar no centro, Soldar no primeiro, Fundir seleção por distância e Remover faces degeneradas: limpam vértices duplicados, quase coincidentes e faces sem área.",
                "Mesclar e Dissolver: juntam elementos selecionados removendo geometria interna desnecessária.",
                "Suavizar vértices: relaxa os vértices selecionados para reduzir quinas.",
                "Solidificar malha: dá espessura à superfície selecionada.",
                "Fundir por distância: junta vértices muito próximos dentro da tolerância informada.",
                "Inflar ou encolher: move a seleção ao longo das normais. Valores positivos inflam e valores negativos encolhem.",
                "Triangular faces: divide cada face selecionada com mais de três lados em triângulos.",
                "Poke faces (leque): cria um vértice no centro de cada face selecionada e liga esse centro aos cantos, formando triângulos em leque.",
                "Preencher buracos: fecha todos os buracos abertos da malha ativa com faces novas.",
                "Separar seleção: move as faces selecionadas para um objeto novo e mantém o resto no objeto ativo.",
                "Simetrizar em X: corta a malha no plano X zero, descarta o lado negativo e espelha o lado positivo para deixar o modelo simétrico.",
                "Apagar: remove os elementos selecionados.",
                "Inverter normais e Recalcular normais para fora: corrigem o lado visível das faces, importante para iluminação e exportação."
            ),
            titledSteps(
                "Seleções inteligentes no menu Editar",
                "Selecionar similares: usa o primeiro elemento selecionado como referência e marca os que combinam por lados, normal ou área nas faces, ou comprimento e ângulo entre faces nas arestas.",
                "Selecionar contorno e Selecionar não manifold: marcam bordas abertas ou arestas com mais de duas faces.",
                "Selecionar por lados: marca todas as faces com o número de lados escolhido.",
                "Caminho mais curto: com dois pontos selecionados, marca o menor caminho de arestas entre eles."
            ),
            titledSteps(
                "Operações do menu Objeto",
                "Aplicar transformação: grava posição, rotação e escala na malha e deixa o objeto com transformação limpa.",
                "Redimensionar: define as dimensões da malha ativa em X, Y e Z. Use 0 em um eixo para manter o valor atual.",
                "Origem no centro da geometria: move a origem do objeto para o centro da malha sem mudar o lugar dela na cena.",
                "Apoiar na grade: desce o objeto até que a parte mais baixa encoste no plano da grade.",
                "Juntar objetos visíveis: reúne todos os objetos visíveis na malha ativa, mantendo o lugar de cada um na cena.",
                "Separar partes soltas: transforma cada pedaço desconectado da malha ativa em um objeto próprio."
            ),
            paragraph(
                "O painel Objeto mostra as dimensões atuais da malha ativa, calculadas a partir da caixa que envolve a geometria."
            ),
            paragraph(
                "Dica de fluxo: comece bloqueando a forma com primitivas e transformações, depois use Extrudar e Inserir para detalhar, e deixe Bisel, Subdividir e Suavizar para o acabamento."
            )
        )
    ),
    ManualChapter(
        title = "Modificadores",
        summary = "Pilha não destrutiva, reordenação, presets, cópia entre objetos e modificadores de produção.",
        blocks = listOf(
            paragraph(
                "Os modificadores ficam na aba Modificadores do painel e alteram o resultado sem apagar a malha original. Você pode ativar, desativar, reordenar, copiar, salvar como preset e aplicar um a um ou todos de uma vez."
            ),
            bullets(
                "Espelho: reflete o objeto em um dos eixos, com opção de cortar no plano para não duplicar a parte central.",
                "Array: repete o objeto em linha ao longo de um eixo, com quantidade e deslocamento.",
                "Subdivisão: suaviza com Catmull-Clark e tem níveis separados de Viewport e Render, de 0 a 4. O viewport usa o nível de visualização; exportações OBJ, STL e GLB usam o nível de renderização. Respeita marcas de crease das arestas e tem opção de manter cantos totalmente vinculados na posição original.",
                "Solidificar: dá espessura à superfície do objeto.",
                "Triangular: transforma as faces em triângulos para exportação ou acabamento.",
                "Bisel: chanfra as arestas com largura e segmentos.",
                "Booleano: combina com outro objeto ou com toda uma coleção por união, diferença ou interseção, com tolerância de solda ajustável e tratamento de faces coplanares. Malhas pequenas usam aritmética racional exata; malhas densas usam o caminho tolerante para manter a resposta interativa.",
                "Deformar simples: torce, afunila, dobra ou estica o objeto ao redor de X, Y ou Z, com ângulo ou fator ajustável.",
                "Moldar em forma: puxa os vértices em direção a uma esfera, cilindro ou cubo, com intensidade de 0 a 1 e eixo do cilindro escolhido.",
                "Deslocar: move os vértices pelas normais ou por um eixo, amostrando ruído, Voronoi ou a cor dos vértices, com coordenadas de objeto, UV ou globais.",
                "Fundir: junta vértices próximos dentro da distância informada, mantendo o primeiro ou movendo para o centro do grupo.",
                "Suavizar: relaxa os vértices repetidas vezes em todas as direções ou só em um eixo.",
                "Parafuso (Screw): revolve o perfil em torno de um eixo com passos, ângulo e passo de hélice, fundindo as pontas em um giro completo.",
                "Arame (Wireframe): transforma cada aresta em uma faixa com espessura, em tamanho fixo ou relativo ao objeto.",
                "Decimar: reduz a malha por colapso de arestas com erro quadrático ou por remoção planar com ângulo limite, com proporção de vértices e limite opcional de triângulos.",
                "Encolher no alvo (Shrinkwrap): projeta os vértices na superfície de outro objeto pelo ponto mais próximo, pelo vértice mais próximo ou ao longo da normal, com deslocamento.",
                "Gaiola (Lattice): deforma a malha por interpolação com os pontos de outro objeto tratado como grade de controle.",
                "Curva: deforma a malha ao longo do caminho de outro objeto, dobrando para o lado ou esticando, usando a ordem dos vértices do caminho.",
                "Pele (Skin): gera volume ao redor das arestas com raio ajustável, fechando pontas e vértices isolados com tampas.",
                "Multirresolução: subdivide a malha em níveis de 1 a 4 para preparar a escultura. Para esculpir guardando os níveis intermediários, use o painel Escultura.",
                "Remesh: recria a malha em voxels, em blocos com faces quadradas ou em voxels seguidos de suavização, com tamanho de voxel e iterações de suavização ajustáveis."
            ),
            paragraph(
                "Na pilha, as setas mudam a ordem em que os modificadores são calculados, o quadrado liga e desliga cada um, Aplicar este modificador grava na malha o resultado até aquele ponto da pilha e Aplicar todos grava de uma vez."
            ),
            paragraph(
                "Você pode copiar a pilha inteira do objeto ativo para outro objeto da cena e salvar pilhas como presets, que ficam guardados no projeto, podem ser aplicados a qualquer objeto e removidos quando não forem mais úteis. Ao salvar sem nome, o preset recebe um nome automático; salvar com o nome de um preset existente substitui a pilha guardada."
            ),
            note(
                "Se um Booleano ficar sem efeito, escolha o objeto alvo ou a coleção no painel do modificador. Se o alvo for apagado, o modificador é desligado automaticamente."
            )
        )
    ),
    ManualChapter(
        title = "Escultura digital",
        summary = "Pincéis, simetria X, Y e Z, máscara, topologia dinâmica, multirresolução, pressão de caneta e remalhagem por voxels.",
        blocks = listOf(
            paragraph(
                "O modo Esculpir serve para dar forma a criaturas, roupas, terrenos e detalhes orgânicos que não saem bem de primitivas e extrusões. Ligue o modo pelo botão Esculpir na coluna de ferramentas ou pelo seletor de modo acima do viewport."
            ),
            bullets(
                "Desenhar: sobe ou afunda a superfície ao longo das normais.",
                "Inflar: expande ou contrai a região ao redor do pincel.",
                "Suavizar: aproxima os vértices da média dos vizinhos, alisando quinas e marcas.",
                "Puxar: agarra a região sob o pincel e arrasta junto com o dedo, mantendo o resto da forma.",
                "Achatar: comprime a região em direção ao plano do ponto tocado.",
                "Pinçar: junta os vértices na direção do centro do pincel, criando vincos e cristas.",
                "Torcer: gira a região ao redor da normal do ponto tocado.",
                "Camada: constrói ou retira volume em relação ao plano da superfície, formando camadas e platôs.",
                "Vinco: marca uma linha funda e estreita na direção do pincel, bom para dobras e detalhes duros.",
                "Dobrar: cria uma dobra com crista e vale dos dois lados do traço.",
                "Esticar: espalha ou comprime a superfície para fora do centro do pincel.",
                "Padrão: aplica uma variação ondulada regular na região tocada.",
                "Máscara: pinta proteção na superfície. Áreas mascaradas recebem menos efeito dos outros pincéis e ficam escuras no viewport."
            ),
            paragraph(
                "No painel Escultura você escolhe o pincel, o raio em pixels de tela, a força e a direção Adicionar ou Subtrair. As simetrias X, Y e Z podem ficar ativas ao mesmo tempo e repetem cada pincelada do outro lado dos planos locais do objeto."
            ),
            paragraph(
                "A seção Máscara tem os botões Inverter e Limpar. Use Inverter para trocar a área protegida pela área livre e Limpar para remover a máscara inteira antes de continuar esculpindo."
            ),
            paragraph(
                "Com uma caneta compatível, o Caligo Modeler usa a pressão para escalar a força do pincel e a inclinação para deslocar levemente o ponto de ação. O dedo e o mouse continuam funcionando com força cheia."
            ),
            paragraph(
                "A Topologia dinâmica adiciona triângulos dentro do raio do pincel durante a escultura, com o controle Detalhe definindo o tamanho máximo das arestas. O crescimento é ilimitado e depende só da memória do aparelho; cada pincelada com topologia dinâmica guarda um retrato completo para desfazer."
            ),
            paragraph(
                "A Multirresolução guarda níveis de subdivisão Catmull-Clark do objeto ativo. Use Subdividir multirresolução para criar o próximo nível, Descer e Subir para alternar entre os níveis guardados e continuar esculpindo em cada um. Operações estruturais e desfazer fora da escultura reiniciam o cache de níveis."
            ),
            titledSteps(
                "Fluxo recomendado para esculpir",
                "Comece com uma primitiva ou malha simples e aplique transformações indesejadas antes de esculpir.",
                "Toque em Remalhar por voxels com uma resolução moderada (entre 40 e 80) para obter uma malha uniforme em quads.",
                "Ative a Simetria em X e bloqueie a forma geral com Desenhar, Camada e Puxar usando raio grande e força média.",
                "Aumente a resolução com nova remalhagem, Subdividir malha ou Multirresolução e refine detalhes com raio menor.",
                "Use Suavizar para limpar marcas fortes, Achatar para planos, Pinçar e Vinco para vincos e dobras, e Máscara para proteger partes que não devem mudar."
            ),
            paragraph(
                "A escultura age na malha base do objeto ativo. Modificadores continuam visíveis e são recalculados por cima do resultado; se quiser esculpir o resultado deles, aplique os modificadores antes. Cada pincelada vira um passo no histórico e guarda só as posições e valores de máscara dos vértices alterados, o que mantém o desfazer viável em malhas densas."
            ),
            note(
                "A remalhagem por voxels recria a superfície a partir de uma grade de distância. Resoluções altas geram mais detalhe, mais faces e mais memória; em objetos muito grandes prefira começar com resolução menor e subir aos poucos. A malha precisa estar fechada ou quase fechada para a remalhagem sair correta."
            ),
            paragraph(
                "Antes de remalhar por voxels ou subdividir, o Caligo Modeler mostra quantas faces e vértices a malha tem hoje e uma estimativa do resultado. A operação só começa depois que você confirma, porque essas duas ferramentas podem multiplicar bastante a quantidade de geometria."
            ),
            paragraph(
                "A escultura não impõe limite artificial de vértices ou triângulos. O limite é a memória do aparelho: o aplicativo usa um orçamento baseado na RAM total e avisa com uma mensagem clara quando uma operação não cabe. Em objetos de material único, sem UV nem cor por canto, o viewport atualiza apenas a região tocada pelo pincel em vez de reconstruir a malha inteira a cada movimento. Em malhas acima de 200 mil faces, o viewport simplifica o wireframe: no modo Objeto aparece só a caixa delimitadora e nos modos de edição só os elementos selecionados, sem limitar a malha nem as ferramentas."
            ),
            paragraph(
                "Durante a escultura, dois dedos giram, movem e aproximam a câmera sem risco de marcar a malha. Com mouse, o botão direito orbita e o botão do meio desloca; o botão esquerdo esculpe. O anel laranja no viewport mostra o raio e o ponto exato onde o pincel vai agir."
            )
        )
    ),
    ManualChapter(
        title = "Cores e materiais",
        summary = "Cor por objeto e por face, vários slots, mapas de textura, texturas procedurais, mapeamento, grafo de nós e modos de visualização.",
        blocks = listOf(
            paragraph(
                "Cada objeto tem um ou mais materiais, e cada material tem cor, rugosidade, metalicidade, emissivo, opacidade, mapas de textura e mapeamento. Ajuste tudo na aba Objeto do painel de propriedades."
            ),
            bullets(
                "O seletor de cor tem roda de matiz e saturação, barra de valor, campos hexadecimal e RGB/HSV editáveis e comparação antes e depois.",
                "A prévia muda no objeto em tempo real. Cancelar restaura a cor original e Aplicar confirma.",
                "Cores recentes ficam guardadas para reutilizar a mesma paleta entre objetos.",
                "Rugosidade controla o quanto a superfície espalha a luz. Valores baixos deixam reflexos mais definidos.",
                "Metalicidade deixa a superfície com aparência metálica.",
                "Emissivo e opacidade permitem superfícies que brilham e superfícies translúcidas.",
                "Sombreamento: Plano mostra as faces sem suavizar, Automático suaviza ângulos até 40 graus e Suave suaviza toda a malha."
            ),
            titledSteps(
                "Como usar vários materiais no mesmo objeto",
                "Na seção Materiais, toque em + Slot para criar um material novo e escolha a cor, a rugosidade, a metalicidade e a opacidade dele.",
                "Use Atribuir ao objeto para aplicar o slot ativo em todas as faces ou Às faces para aplicar só nas faces selecionadas no modo Face.",
                "Selecione o slot na lista para editá-lo. Remover último apaga o último slot e devolve as faces dele ao primeiro material."
            ),
            paragraph(
                "GLB e GLTF importados trazem os materiais e as texturas de cor base para os slots do objeto. Use Gerar UV em caixa para criar coordenadas de textura simples quando a malha ainda não tem UV; a textura passa a aparecer no viewport e nas exportações que suportam material."
            ),
            bullets(
                "Mapas de textura: além da cor base, o material aceita mapa normal, mapa de rugosidade e metalicidade (MR) e mapa de oclusão, com força de normal e força de oclusão ajustáveis.",
                "Importar imagem copia uma imagem do aparelho para dentro do projeto, reduzindo o maior lado para até 2048 pixels, e já a atribui à cor base.",
                "Texturas procedurais: Ruído, Voronoi, Onda, Tabuleiro, Gradiente, Musgrave e Fractal, geradas em 256 x 256 e aplicadas à cor base do slot ativo quando o grafo está desligado.",
                "Mapeamento: UV, Caixa, Esfera, Cilindro e Objeto, com escala U e V, deslocamento U e V e rotação em graus.",
                "Modos de visualização no viewport, no canto superior direito: Sólido mostra só cores e iluminação, Material aplica as texturas e Render realça o acabamento."
            ),
            titledSteps(
                "Como criar uma textura procedural e ajustar o mapeamento",
                "Com um objeto selecionado, abra a aba Objeto e role até Cores e materiais.",
                "Em Texturas procedurais, toque em um dos sete tipos. A textura é criada na cena e aplicada à cor base do slot ativo.",
                "Em Mapeamento, escolha UV, Caixa, Esfera, Cilindro ou Objeto e ajuste escala, deslocamento e rotação até o padrão ficar do tamanho certo.",
                "Use os seletores Base, Normal, MR e Oclusão para trocar a imagem de cada mapa, ou o botão de limpar para deixar o mapa vazio."
            ),
            paragraph(
                "Usar nós do material ativa o editor de grafo. Enquanto o grafo está ligado, ele controla cor, mapas e mapeamento, e os seletores simples de imagem e mapeamento ficam ocultos. O grafo padrão já vem com Saída, Principled BSDF, Imagem, UV Map e Mapeamento conectados. Use Adicionar nó para incluir novos nós, ajuste os parâmetros em cada cartão e use a seção Conexões para ligar uma saída a uma entrada. Conexões inválidas ou que formariam ciclos são recusadas, cada entrada aceita uma única conexão e os nós Saída e Principled não podem ser removidos. Ao desligar os nós, valem os últimos valores compilados."
            ),
            bullets(
                "Nós disponíveis: Saída, Principled BSDF, Imagem, UV Map, Mapeamento, Mistura de cor, Rampa de cor, Matemática, Bump e Normal Map.",
                "Bump e Normal Map ligados à entrada Normal do Principled geram um mapa normal embutido no material.",
                "Matemática, Rampa de cor e Mistura de cor ligadas a entradas do Principled geram mapas compilados de cor, rugosidade e metalicidade.",
                "Grafo padrão restaura os cinco nós iniciais sem apagar as imagens da cena."
            ),
            note(
                "Cada slot tem seus próprios campos, imagens, mapeamento e grafo. Cores por canto de face, camadas de UV, imagens e camadas de pintura ficam guardadas no projeto v8 e sobrevivem a operações que preservam os atributos da malha; para desdobrar, projetar e empacotar use a aba UV."
            )
        )
    ),
    ManualChapter(
        title = "Pintura e bake",
        summary = "Pintura de textura e de vértice, camadas com máscara, projeção de textura e bake para cor, normal, oclusão e luz.",
        blocks = listOf(
            paragraph(
                "O modo Pintura pinta diretamente sobre o objeto ativo em dois domínios: textura, que grava em camadas RGBA sobre o material, e vértice, que grava cor por canto de face ou uma cor compartilhada por vértice. Para pintar textura, o objeto precisa ter UVs; use a aba UV para desdobrar ou projetar antes."
            ),
            titledSteps(
                "Pintar em camadas no modo Textura",
                "Selecione o objeto, toque no botão Pintura da coluna esquerda ou escolha Pintura no seletor de modo e fique no domínio Textura.",
                "No painel Pintura, toque em + Camada para criar a primeira camada. Ela nasce transparente e é composta sobre a cor base do material, ou sobre a imagem base quando o material já tinha um mapa de cor.",
                "Escolha a cor, o raio, a força e a dureza. Pincel pinta, Borracha apaga a camada ativa, Conta-gotas captura a cor sob o toque, Preenchimento espalha a cor por região contínua com tolerância, Filtro tinge a camada ativa e Projeção amostra uma imagem crua do projeto.",
                "Ajuste opacidade, modo de mistura, visibilidade e a máscara da camada. Ative Pintar máscara para pintar preto ou branco na máscara; a força da máscara controla o quanto ela protege e Inverter troca as áreas protegidas e livres.",
                "Cada pincelada vira um passo no desfazer. Remover todas as camadas devolve o material à cor ou imagem base original."
            ),
            bullets(
                "Ferramentas: Pincel, Borracha, Conta-gotas, Preenchimento, Filtro e Projeção. O Conta-gotas e o Filtro agem no toque; nas demais, arraste sobre a malha.",
                "Camadas: a lista mostra as camadas de cima para baixo. Toque para ativar, use o olho para mostrar ou ocultar, Subir e Descer para mudar a ordem, Renomear para trocar o nome e a lixeira para remover.",
                "Mistura: Misturar, Multiplicar, Somar, Tela, Sobrepor, Subtrair, Escurecer e Clarear.",
                "Máscara: cada camada pode ter uma máscara própria em tons de cinza. O canal vermelho define a proteção, com inversão e força ajustáveis.",
                "Projeção: escolha uma imagem crua da cena, como uma textura procedural ou uma textura assada, e ajuste a escala. A projeção usa as coordenadas de objeto para amostrar a imagem no ponto tocado.",
                "Vértice: no domínio Cantos cada canto de face recebe sua própria cor; no domínio Vértices a cor é compartilhada por todos os cantos do mesmo vértice. Use Preencher tudo ou Preencher seleção para aplicar a cor de uma vez.",
                "Visualização: a pintura aparece no viewport nos modos Material e Render. Em Sólido o viewport ignora as texturas.",
                "Bake: escolha o tamanho de 256, 512, 1024 ou 2048 e toque em Cor, Normal, Oclusão ou Luz. O bake gera uma imagem crua na cena a partir das UVs do objeto ativo; atribua a imagem no material desejado. A oclusão usa raios e a luz soma as luzes da cena multiplicadas pela cor do material.",
                "Exportação: o GLB grava as UVs, os materiais por slot, as texturas embutidas em PNG, as cores por canto, o emissivo, a opacidade, o mapa de oclusão, a escala do mapa normal e o mapa de rugosidade e metalicidade."
            ),
            note(
                "O modo Pintura não altera a geometria. Em objetos sem UVs a pintura de textura não tem onde gravar; use o domínio Vértice ou gere UVs na aba UV. As camadas, as máscaras e a imagem base ficam guardadas no projeto v8."
            )
        )
    ),
    ManualChapter(
        title = "UV",
        summary = "Camadas de UV, costuras, desdobramento, projeções, empacotamento, editor 2D e exportação de layout.",
        blocks = listOf(
            paragraph(
                "A aba UV do painel de propriedades reúne as ferramentas para desdobrar a malha ativa e preparar a textura. Um objeto pode ter várias camadas de UV; a camada ativa é a que aparece no viewport, no editor 2D e nas exportações."
            ),
            titledSteps(
                "Desdobrar e empacotar em poucos passos",
                "Selecione o objeto e abra a aba UV.",
                "Para uma peça simples, toque em Cubo, Cilindro ou Esfera e escolha o eixo da projeção. Para uma forma orgânica, use Ângulo, Conformal ou Mín. esticamento.",
                "Se quiser controlar onde a malha abre, no modo Aresta selecione as arestas e use Marcar como costura; o ângulo da seção Costuras marca de uma vez todas as arestas acima do limite.",
                "Ajuste a margem e toque em Empacotar para encaixar as ilhas dentro do quadrado de 0 a 1 sem sobreposição.",
                "Toque em Abrir editor para ver e editar as UVs em 2D sobre o viewport."
            ),
            bullets(
                "Camadas UV: + Copiar duplica a camada ativa, + Vazia cria uma camada nova e a lixeira remove a camada escolhida. A camada ativa ganha o marcador laranja.",
                "Costuras: as arestas marcadas aparecem em vermelho no viewport quando a malha está nos modos de edição. Costurar junta duas ilhas pela aresta selecionada e Soldar aproxima os cantos; as duas limpam a marca da costura.",
                "Desdobrar: Ângulo dobra a ilha pelas arestas de costura, Conformal distribui o esticamento de modo uniforme e Mín. esticamento relaxa o resultado conformal.",
                "Projeções: Cubo, Cilindro e Esfera usam o eixo escolhido, e Projetar da vista usa a câmera atual do viewport.",
                "Editor 2D: toque para selecionar uma face ou uma ilha, arraste para selecionar em caixa e use dois dedos para mover e aproximar. O modo de seleção Substituir, Somar ou Subtrair vale para o editor de UV e fica sincronizado com a seleção 3D.",
                "Densidade de texel: escolha os pixels por unidade e o tamanho da textura, toque em Aplicar e use Copiar para todas para igualar as ilhas.",
                "Transformar e alinhar: mover em U e V, girar, escalar, espelhar, distribuir e alinhar as ilhas selecionadas.",
                "Avisos: o editor pinta em laranja claro as faces selecionadas, em vermelho as faces com sobreposição e em tom quente o esticamento alto.",
                "Exportar layout: SVG ou PNG transparente com as ilhas da camada ativa vão para Downloads/CaligoModeler."
            ),
            note(
                "O editor de UV trabalha na camada ativa do objeto ativo. Se nenhuma face estiver selecionada no modo de edição, as ferramentas de transformação e alinhamento valem para a malha inteira, como no modo Objeto."
            )
        )
    ),
    ManualChapter(
        title = "Atributos, grupos e cena",
        summary = "Grupos de vértices, marcas de aresta, hierarquia de objetos e coleções.",
        blocks = listOf(
            paragraph(
                "A base de dados do Caligo Modeler guarda atributos por canto de face, grupos de vértices, marcas de aresta, hierarquia entre objetos e coleções. Estes recursos preparam a cena para modificadores, armadura e edição avançada."
            ),
            bullets(
                "Grupos de vértices: crie grupos na aba Objeto, selecione vértices no modo Vértice e use Atribuir para gravar peso nos vértices selecionados. Use a lixeira para remover um grupo.",
                "Marcas de aresta: no modo Aresta, selecione arestas e use Costura, Viva ou Limpar. Os controles Crease e Bisel gravam peso de vinco e de bisel nas arestas selecionadas.",
                "Hierarquia: escolha um pai para o objeto ativo na seção Hierarquia. O filho passa a herdar a transformação do pai e aparece recuado abaixo dele no Outliner. Mover o pai move os filhos; mover o filho age só nele. Um objeto não pode ser pai de si mesmo nem criar um ciclo.",
                "Duplicar um objeto com filhos copia a subárvore inteira e apaga um pai reparenta os filhos para a raiz. Toda importação cria uma raiz principal com o nome do arquivo, e GLB e GLTF mantêm os nós vazios, a hierarquia e as transformações locais dentro dela.",
                "Coleções: na aba Cena, crie coleções, oculte ou mostre uma coleção inteira pelo ícone de olho e mova o objeto ativo para a coleção escolhida. Ocultar uma coleção oculta todos os objetos dela.",
                "UVs: o botão Gerar UV em caixa cria uma camada de UV simples por canto de face para o objeto ativo. A aba UV traz o editor 2D, camadas, desdobramento e empacotamento."
            ),
            note(
                "Projetos antigos dos formatos v1 a v7 abrem normalmente e recebem os valores padrão dos campos novos: um material, coleção Cena, sem pai, sem grupos, sem marcas de aresta, uma camada de UV sincronizada com os cantos gravados e material sem imagens, grafo de nós ou camadas de pintura. O formato v8 guarda emissivo, opacidade, forças, mapeamento, imagens, grafo de todos os slots e camadas de pintura com máscara."
            )
        )
    ),
    ManualChapter(
        title = "Luzes e câmera",
        summary = "Luz de ponto, sol, spotlight, marcadores e câmera da cena.",
        blocks = listOf(
            paragraph(
                "A cena aceita até 8 luzes dinâmicas. Adicione pelo menu Cena ou pela aba Cena do painel e ajuste os parâmetros de cada uma."
            ),
            bullets(
                "Luz de ponto: brilha em todas as direções a partir de uma posição, com alcance e intensidade.",
                "Luz do sol: ilumina de uma direção, como luz externa, com direção e intensidade.",
                "Spotlight: projeta um facho em uma direção, com abertura, alcance e intensidade.",
                "Cada luz tem cor, intensidade, alcance, abertura do facho, posição, direção e visibilidade.",
                "Luzes e câmera aparecem como marcadores no viewport para você posicionar com precisão. Ocultar uma luz no painel desliga a iluminação dela.",
                "Usar vista atual salva o ângulo em que você está como câmera da cena. Ajuste abertura, distância e ângulos pelos controles e use Ir para câmera para voltar ao enquadramento."
            ),
            note(
                "Para renderizar uma imagem da cena, use Arquivo > Exportar PNG. A imagem sai limpa, sem grade, gizmo, marcadores de luz, contornos de seleção ou pontos de edição."
            )
        )
    ),
    ManualChapter(
        title = "Importar e exportar",
        summary = "Formatos aceitos, limites de modelos pesados e onde os arquivos ficam.",
        blocks = listOf(
            paragraph(
                "O Caligo Modeler importa OBJ, STL, GLB e GLTF com buffers embutidos, e exporta OBJ, STL, GLB e PNG do viewport."
            ),
            bullets(
                "Importar modelo aceita arquivos do armazenamento do aparelho. O modelo é centralizado, apoiado na grade e ajustado para cerca de 2 unidades. A importação cria um objeto raiz vazio com o nome do arquivo e coloca todas as partes ou nós de topo como filhos dele; selecione a raiz no Outliner para mover, girar ou escalar o modelo inteiro.",
                "OBJ transforma cada grupo em um filho da raiz, STL vira uma malha filha e GLB e GLTF preservam a hierarquia de nós, materiais PBR, texturas de cor base, UVs e cores por canto.",
                "Exportar OBJ, STL ou GLB grava o arquivo em Downloads/CaligoModeler preservando cores e materiais no GLB. O GLB grava primitivas por slot de material, UVs, cores por canto, texturas embutidas em PNG, emissivo, opacidade, oclusão, escala do mapa normal e mapa de rugosidade e metalicidade.",
                "Exportar PNG renderiza a cena em resolução de tela, 2x ou 4K, com fundo escuro ou transparente, usando a vista atual ou a câmera da cena, e grava em Downloads/CaligoModeler.",
                "A importação roda em segundo plano com aviso de progresso. Você pode continuar acompanhando a tela sem o aplicativo congelar.",
                "Não há limite artificial de vértices, triângulos ou faces. O limite é a memória do aparelho: o aplicativo usa um orçamento baseado na RAM total e, quando a operação não cabe, explica o motivo em português, mantém a cena atual e não fecha."
            ),
            note(
                "Malhas muito densas continuam editáveis. Quando a cena se aproxima do orçamento de memória, o wireframe, as silhuetas e os pontos passam a mostrar só a seleção para manter a navegação fluida, e o autosave automático é pausado. Salve manualmente em Arquivo > Salvar."
            )
        )
    ),
    ManualChapter(
        title = "Projetos e autosave",
        summary = "Salvar, reabrir, recuperar sessão e entender o autosave.",
        blocks = listOf(
            bullets(
                "Arquivo > Salvar guarda o projeto no aparelho. Salvar como cria uma cópia com outro nome.",
                "A aba Arquivo do painel lista os projetos salvos com data e hora. Toque para abrir, use a lixeira para apagar.",
                "O título na barra superior mostra um ponto quando há alterações não salvas.",
                "Alterações não salvas são gravadas automaticamente após 1,5 s de pausa e recuperadas na próxima abertura.",
                "Em cenas que passam de cerca de 70% do orçamento de memória do aparelho o autosave automático é pausado para não travar o aparelho. Salve manualmente em Arquivo > Salvar.",
                "Autosaves que passam da metade do orçamento de memória ou estão corrompidos são descartados na abertura para o aplicativo nunca ficar preso na tela inicial."
            ),
            paragraph(
                "O histórico de desfazer e refazer guarda até 64 passos e tem limite de memória. Em sessões muito longas, passos antigos podem sair do histórico para manter o aplicativo estável."
            )
        )
    ),
    ManualChapter(
        title = "Atualizações",
        summary = "Como verificar e instalar versões novas pelo próprio aplicativo.",
        blocks = listOf(
            paragraph(
                "O Caligo Modeler verifica o canal oficial de releases da Kizuri Studio e avisa quando existe uma versão mais nova. A verificação silenciosa acontece ao abrir o aplicativo e não atrapalha quem está offline."
            ),
            titledSteps(
                "Como atualizar",
                "Abra Ajuda > Atualizações ou toque em Verificar atualizações na janela Sobre.",
                "Se houver uma versão nova, leia as novidades e toque em Baixar e instalar.",
                "Na primeira vez, o Android pede permissão para instalar aplicativos desconhecidos do Caligo Modeler. Ative a permissão e toque em Baixar e instalar novamente.",
                "Confirme a instalação na tela do sistema. Seus projetos salvos e o autosave são mantidos."
            ),
            note(
                "Se você está testando uma versão de desenvolvimento assinada com outra chave, o Android pode recusar a instalação por diferença de assinatura. Nesse caso, desinstale a versão de desenvolvimento antes de instalar a versão estável. Projetos salvos em Downloads/CaligoModeler não são apagados."
            )
        )
    ),
    ManualChapter(
        title = "Mouse, caneta e gestos",
        summary = "Controles alternativos e atalhos de produtividade.",
        blocks = listOf(
            shortcut(
                "Arrastar um dedo fora do gizmo" to "Orbitar a câmera",
                "Dois dedos" to "Deslocar e aproximar",
                "Roda do mouse" to "Aproximar ou afastar",
                "Botão direito arrastando" to "Orbitar",
                "Botão do meio arrastando" to "Deslocar",
                "Toque em X, Y ou Z no gizmo" to "Alinhar a vista ao eixo",
                "Toque longo na lista Cena" to "Abrir ações do objeto"
            ),
            bullets(
                "Use o modo Objeto para posicionar peças inteiras e só depois entre em Vértice, Aresta ou Face para detalhar.",
                "Salve antes de operações grandes, como Subdividir em nível alto ou Booleano.",
                "Ative Snap para trabalhar em medidas redondas e desligue para ajustes finos.",
                "O botão de enquadrar seleção ajuda a inspecionar detalhes sem perder a referência do todo."
            )
        )
    ),
    ManualChapter(
        title = "Primeiro modelo passo a passo",
        summary = "Um tutorial completo: de um cubo a uma peça com luz, câmera e exportação.",
        blocks = listOf(
            paragraph(
                "Vamos construir um suporte simples para celular: uma base achatada, um apoio inclinado e um detalhe chanfrado. O objetivo é praticar o ciclo completo sem pressa."
            ),
            titledSteps(
                "Construindo o suporte",
                "Comece com o cubo inicial. No painel Objeto, ajuste a Escala para achatar a base: X 1,2, Y 0,12 e Z 0,8.",
                "Use Arquivo > Novo projeto para limpar a cena e Adicionar > Cubo para criar o apoio. Mude a Escala para X 1,0, Y 0,5 e Z 0,12.",
                "No painel Objeto, ajuste a Rotação em X para inclinar o apoio em cerca de 20 graus e posicione sobre a base.",
                "Entre no modo Face, selecione a face de cima do apoio e use Malha > Inserir face para criar uma borda interna.",
                "Com a face interna selecionada, use Malha > Extrudar para afundar levemente e criar um encaixe.",
                "No modo Aresta, selecione as arestas externas do apoio e use Malha > Bisel com largura pequena e 2 segmentos para arredondar as quinas.",
                "Adicione um modificador Espelho se quiser criar uma versão simétrica, ou Subdivisão nível 1 para suavizar o conjunto.",
                "Abra a aba Cena, adicione uma luz de ponto acima do suporte e um spotlight lateral para dar destaque. Ajuste intensidade e cor.",
                "Use Visualizar > Usar vista atual como câmera para guardar o melhor ângulo e depois exporte em Arquivo > Exportar PNG, escolhendo 2x ou 4K e o fundo desejado.",
                "Por fim, exporte o modelo em Arquivo > Exportar GLB e confira o arquivo em Downloads/CaligoModeler."
            ),
            note(
                "Não se preocupe em acertar tudo na primeira tentativa. Use Editar > Desfazer sempre que precisar e experimente os modificadores sem medo, porque eles não apagam a malha original."
            )
        )
    ),
    ManualChapter(
        title = "Solução de problemas",
        summary = "Respostas para as dúvidas mais comuns durante o uso.",
        blocks = listOf(
            bullets(
                "O gizmo não aparece: ele só fica ativo nas ferramentas Mover, Girar e Escalar, com um objeto visível selecionado.",
                "Uma operação não faz nada: confira o modo ativo e se há elementos selecionados. Bisel, Loop cut, Girar perfil e Ponte precisam de arestas ou faces selecionadas.",
                "A Faca não marca pontos: toque diretamente sobre a malha ativa. Se o toque não encontrar a superfície, tente mais perto do centro de uma face.",
                "O Cursor 3D não está onde você espera: use a aba Precisão para digitar a posição, capturar no viewport ou escolher Cursor 3D como pivô.",
                "O modelo importado parece grande ou fora da tela: use Visualizar > Enquadrar tudo ou o botão de enquadramento no canto do viewport.",
                "A importação foi recusada: o modelo não coube no orçamento de memória do aparelho. Feche outros aplicativos, reduza o modelo no aplicativo de origem ou tente em um aparelho com mais RAM.",
                "Um modificador Booleano ficou sem efeito: escolha o objeto alvo no painel Modificadores. Se o alvo for apagado, o modificador é desligado.",
                "Uma luz não ilumina: verifique se ela está visível na aba Cena e se a intensidade não está em zero.",
                "O autosave foi descartado: o arquivo anterior era grande demais ou estava corrompido. O aplicativo abre uma cena nova para não travar; seus projetos salvos manualmente continuam na aba Arquivo.",
                "A atualização não instala: ative a permissão de instalar aplicativos desconhecidos para o Caligo Modeler. Se a versão instalada for de desenvolvimento, desinstale-a antes por causa da assinatura diferente.",
                "Para recomeçar do zero: Arquivo > Novo projeto. Salve o projeto atual antes se quiser guardá-lo."
            ),
            note(
                "Se algo continuar estranho, feche e abra o aplicativo. O autosave recupera a última sessão e o histórico de desfazer é limpo, mas os projetos salvos ficam intactos."
            )
        )
    )
)

@Composable
fun ManualDialog(onDismiss: () -> Unit) {
    var chapter by remember { mutableIntStateOf(0) }
    val scroll = rememberScrollState()
    val current = MANUAL_CHAPTERS[chapter.coerceIn(0, MANUAL_CHAPTERS.size - 1)]

    LaunchedEffect(chapter) {
        scroll.scrollTo(0)
    }

    Dialog(
        onDismissRequest = onDismiss,
        properties = DialogProperties(usePlatformDefaultWidth = false)
    ) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier
                .fillMaxSize()
                .padding(12.dp)
        ) {
            Column(modifier = Modifier.fillMaxSize()) {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.InkLift)
                        .padding(start = 14.dp, end = 8.dp, top = 7.dp, bottom = 7.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            text = "Manual do Caligo Modeler",
                            style = MaterialTheme.typography.titleSmall,
                            color = Kz.Paper
                        )
                        Text(
                            text = "Guia completo para começar do zero",
                            style = MaterialTheme.typography.labelSmall,
                            color = Kz.Muted
                        )
                    }
                    FlatButton(text = "Fechar", onClick = onDismiss)
                }
                HDivider()
                Row(modifier = Modifier.weight(1f)) {
                    Column(
                        modifier = Modifier
                            .width(196.dp)
                            .fillMaxHeight()
                            .background(Kz.InkLift)
                            .verticalScroll(rememberScrollState())
                            .padding(vertical = 4.dp)
                    ) {
                        MANUAL_CHAPTERS.forEachIndexed { index, item ->
                            val selected = index == chapter
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .background(if (selected) Kz.PanelHigher else Kz.InkLift)
                                    .clickable { chapter = index }
                                    .padding(start = 0.dp, end = 6.dp, top = 6.dp, bottom = 6.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Box(
                                    modifier = Modifier
                                        .width(3.dp)
                                        .height(20.dp)
                                        .background(if (selected) Kz.Ember else Kz.InkLift)
                                )
                                Spacer(Modifier.width(8.dp))
                                Text(
                                    text = "${index + 1}".padStart(2, '0'),
                                    style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
                                    color = if (selected) Kz.Ember else Kz.MutedDark
                                )
                                Spacer(Modifier.width(7.dp))
                                Text(
                                    text = item.title,
                                    style = MaterialTheme.typography.labelMedium.copy(
                                        fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Normal
                                    ),
                                    color = if (selected) Kz.Paper else Kz.PaperDim,
                                    maxLines = 1
                                )
                            }
                        }
                    }
                    Box(
                        modifier = Modifier
                            .width(1.dp)
                            .fillMaxHeight()
                            .background(Kz.Border)
                    )
                    Column(
                        modifier = Modifier
                            .weight(1f)
                            .fillMaxHeight()
                            .verticalScroll(scroll)
                            .padding(horizontal = 16.dp, vertical = 12.dp)
                    ) {
                        Text(
                            text = current.title,
                            style = MaterialTheme.typography.titleMedium,
                            color = Kz.Paper
                        )
                        Spacer(Modifier.height(3.dp))
                        Text(
                            text = current.summary,
                            style = MaterialTheme.typography.bodySmall,
                            color = Kz.Muted
                        )
                        Spacer(Modifier.height(10.dp))
                        current.blocks.forEach { block ->
                            ManualBlockView(block)
                            Spacer(Modifier.height(8.dp))
                        }
                        Spacer(Modifier.height(6.dp))
                    }
                }
                HDivider()
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(horizontal = 10.dp, vertical = 7.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    FlatButton(
                        text = "Anterior",
                        onClick = { if (chapter > 0) chapter -= 1 },
                        enabled = chapter > 0
                    )
                    Spacer(Modifier.width(6.dp))
                    FlatButton(
                        text = "Próximo",
                        onClick = { if (chapter < MANUAL_CHAPTERS.size - 1) chapter += 1 },
                        enabled = chapter < MANUAL_CHAPTERS.size - 1,
                        primary = chapter < MANUAL_CHAPTERS.size - 1
                    )
                    Spacer(Modifier.weight(1f))
                    Text(
                        text = "Capítulo ${chapter + 1} de ${MANUAL_CHAPTERS.size}",
                        style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
                        color = Kz.Muted
                    )
                }
            }
        }
    }
}

@Composable
private fun ManualBlockView(block: ManualBlock) {
    when (block) {
        is ManualBlock.Paragraph -> {
            Text(
                text = block.text,
                style = MaterialTheme.typography.bodySmall.copy(lineHeight = 18.sp),
                color = Kz.PaperDim
            )
        }
        is ManualBlock.Steps -> {
            if (block.title != null) {
                Text(
                    text = block.title,
                    style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
                    color = Kz.Paper
                )
                Spacer(Modifier.height(5.dp))
            }
            Column(verticalArrangement = Arrangement.spacedBy(5.dp)) {
                block.items.forEachIndexed { index, item ->
                    Row(modifier = Modifier.fillMaxWidth()) {
                        Text(
                            text = "${index + 1}.",
                            style = MaterialTheme.typography.labelSmall.copy(
                                fontFamily = PlexMono,
                                fontWeight = FontWeight.SemiBold
                            ),
                            color = Kz.Ember,
                            modifier = Modifier.width(22.dp)
                        )
                        Text(
                            text = item,
                            style = MaterialTheme.typography.bodySmall.copy(lineHeight = 18.sp),
                            color = Kz.PaperDim,
                            modifier = Modifier.weight(1f)
                        )
                    }
                }
            }
        }
        is ManualBlock.Bullets -> {
            Column(verticalArrangement = Arrangement.spacedBy(5.dp)) {
                block.items.forEach { item ->
                    Row(modifier = Modifier.fillMaxWidth()) {
                        Text(
                            text = "•",
                            style = MaterialTheme.typography.bodySmall,
                            color = Kz.Ember,
                            modifier = Modifier.width(16.dp)
                        )
                        Text(
                            text = item,
                            style = MaterialTheme.typography.bodySmall.copy(lineHeight = 18.sp),
                            color = Kz.PaperDim,
                            modifier = Modifier.weight(1f)
                        )
                    }
                }
            }
        }
        is ManualBlock.Note -> {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(Kz.InkLift, FlatShape)
                    .border(1.dp, Kz.BorderSoft, FlatShape)
                    .padding(horizontal = 10.dp, vertical = 8.dp)
            ) {
                Text(
                    text = block.text,
                    style = MaterialTheme.typography.bodySmall.copy(lineHeight = 18.sp),
                    color = Kz.PaperDim
                )
            }
        }
        is ManualBlock.Shortcut -> {
            Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                block.rows.forEach { (key, description) ->
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(Kz.InkLift, FlatShape)
                            .padding(horizontal = 8.dp, vertical = 5.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text(
                            text = key,
                            style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
                            color = Kz.Ember,
                            modifier = Modifier.weight(1f)
                        )
                        Spacer(Modifier.width(10.dp))
                        Text(
                            text = description,
                            style = MaterialTheme.typography.bodySmall,
                            color = Kz.PaperDim,
                            modifier = Modifier.weight(1f)
                        )
                    }
                }
            }
        }
    }
}
