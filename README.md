# Caligo Modeler

Modelador 3D poligonal para Android, feito pela Kizuri Studio. Aplicativo nativo em Kotlin e C++ com renderização OpenGL ES 3.2.

## Baixar e instalar

O APK de desenvolvimento mais recente fica na release `dev`:

https://github.com/KizuriStudio/caligo-modeler/releases/download/dev/CaligoModeler-dev.apk

Requisitos: Android 8.0 (API 26) ou superior com OpenGL ES 3.2. O aplicativo abre em modo paisagem.

Ao instalar pela primeira vez, permita a instalação de fontes desconhecidas para o navegador ou gerenciador de arquivos usado no download. Atualizações posteriores instalam por cima sem perder os projetos salvos.

## Interface

Layout de área de trabalho em modo paisagem, com tema escuro neutro:

- Barra de menus no topo: Arquivo, Editar, Visualizar, Adicionar, Malha e Objeto.
- Coluna de ferramentas à esquerda: Selecionar, Mover, Girar, Escalar, caixa de seleção e loop cut.
- Viewport central com seletor de modo, opções da ferramenta ativa, vistas Persp, Topo, Frente, Lado, botão Ortográfica e enquadramento.
- Painel direito com Outliner da cena e Propriedades (objeto, modificadores e arquivo).
- Barra de status inferior com dica da ferramenta e estatísticas da malha.
- Gizmo 3D no estilo Blender: setas com pontas cônicas para mover, anéis para girar e cubos para escalar, com destaque na alça ativa.

## Recursos da versão 0.2

- Primitivas: cubo, esfera, cilindro, cone, toro e plano.
- Modos de edição: Objeto, Vértice, Aresta e Face.
- Seleção por toque, caixa de seleção, selecionar tudo, limpar e inverter.
- Transformação: mover, girar e escalar com alças 3D, trava de eixo e entrada de valor exato.
- Operações de malha: extrudar, inserir face, bisel, subdividir, loop cut, mesclar, dissolver, duplicar e deletar.
- Modificadores não destrutivos: Espelho, Array e Subdivisão (Catmull-Clark, níveis 1 e 2).
- Cor por objeto, rugosidade e metalicidade.
- Desfazer e refazer.
- Projetos próprios em `.caligo` salvos no aparelho.
- Importação de OBJ e STL.
- Exportação de OBJ, STL e GLB para Downloads/CaligoModeler.
- Câmera com órbita, deslocamento, zoom, vistas (Persp, Topo, Frente, Lado) e enquadramento.

## Controles

- Na ferramenta Selecionar, toque seleciona. Arraste fora de objetos para orbitar a câmera.
- Nas ferramentas Mover, Girar e Escalar, a transformação só começa quando o toque acerta uma alça do gizmo. Arrastar fora do gizmo orbita a câmera, como no Blender.
- A alça central do gizmo transforma no eixo livre; as setas, anéis e cubos X, Y e Z travam o eixo.
- Dois dedos deslocam a câmera e a pinça aproxima ou afasta, em qualquer ferramenta.
- Caixa armada: arraste com um dedo para marcar uma região.
- Loop cut: toque em uma aresta para inserir o corte; o campo T define a posição.
- Valor exato: use o botão Valor na faixa de opções para digitar o deslocamento, ângulo ou fator de escala.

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
