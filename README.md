# Caligo Modeler

Modelador 3D poligonal para Android, feito pela Kizuri Studio. Aplicativo nativo em Kotlin e C++ com renderização OpenGL ES 3.2.

## Baixar e instalar

O APK de desenvolvimento mais recente fica na release `dev`:

https://github.com/KizuriStudio/caligo-modeler/releases/download/dev/CaligoModeler-dev.apk

Requisitos: Android 8.0 (API 26) ou superior com OpenGL ES 3.2.

Ao instalar pela primeira vez, permita a instalação de fontes desconhecidas para o navegador ou gerenciador de arquivos usado no download. Atualizações posteriores instalam por cima sem perder os projetos salvos.

## Recursos da versão 0.1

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

- Ferramenta Selecionar: um dedo orbita, toque seleciona, dois dedos deslocam e a pinça aproxima.
- Caixa armada: arraste com um dedo para marcar uma região.
- Loop cut: toque em uma aresta para inserir o corte.
- Ferramentas Mover, Girar e Escalar: arraste nas alças coloridas (X, Y, Z) ou use o eixo selecionado na faixa de contexto. Dois dedos orbitam e aproximam.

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
