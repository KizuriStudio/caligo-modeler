# Clips de animação rigada: importação, edição e glTF/GLB

* **Autor:** El Elefante
* **Estado:** Aprovado para Implementação
* **Data:** 2026-12-31

> Incremento da Fase 9; não reduz o roadmap. Animação de câmera/objeto/luz/material, constraints, Dope Sheet e editor de curvas seguem pendentes.

---

## 1. Problema, Objetivos e Alcance

* **Problema:** O importador mistura os 19 clips do Anaconda e ignora 27 nós animados fora de `skin.joints`; Needles tem 1 clip/162 juntas e dois canais de morph weights com 3 targets cada. O exportador assa pose e perde skin/animação; binds nativos precisam manter pose de repouso.
* **Objetivos:** preservar binds, actions independentes, nós auxiliares e morph targets animados; round-trip de skin, hierarquia, canais, duração e pose.
* **Não objetivos deste incremento:** animação de câmera/objetos/luzes/materiais, FBX, constraints, Dope Sheet e editor de curvas. Permanecem no roadmap e não podem ser marcados concluídos por este incremento.

---

## 2. Experiência de Usuário e Histórias

### HU-1: Criar e selecionar uma ação
* **Como** artista, quero criar e nomear uma ação para animar sem misturar keyframes de outros clips.
* **Dado:** armadura sem ações ou com ações existentes.
* **Quando:** aciono “Nova ação”, informo nome não vazio/não duplicado e confirmo.
* **Então:** ação aparece selecionada; cancelar ou nome inválido não muda projeto. Nome vazio/duplicado mostra erro acessível, mantém valor digitado e foco no campo. Sem ação, painel oferece CTA de criação e desabilita play/key.

### HU-2: Selecionar e editar um clip existente
* **Como** artista, quero alternar entre clips importados sem alterar os demais.
* **Dado:** armadura com ao menos duas actions.
* **Quando:** seleciono outra action e altero quadro/inserto key.
* **Então:** preview e edição usam apenas a action ativa; todas as outras preservam keys e poses.

### HU-3: Reproduzir e inserir key
* **Como** artista, quero reproduzir uma ação e registrar a pose do osso selecionado no quadro atual.
* **Dado:** ação ativa, quadro dentro do range, osso selecionado e mesh com morph targets.
* **Quando:** reproduzo/scrub ou aciono “Inserir chave”.
* **Então:** preview avalia os morph weights da ação ativa no quadro atual; somente ação ativa muda. Inserir key grava TRS do osso nos três canais translation/rotation/scale e substitui as keys daquele osso/frame; não altera morph weights. Ao alcançar frameEnd, playback faz loop para frameStart.

### HU-4: Exportar animação
* **Como** artista, quero exportar o personagem para continuar em outra ferramenta.
* **Dado:** mesh vinculada e uma ou mais ações.
* **Quando:** exporto GLB, independentemente da ação selecionada.
* **Então:** GLB contém todas as ações, canais TRS de nós auxiliares e morph weights/targets; seleção afeta somente preview/edição. Blender e Caligo mantêm hierarquia, skin, duração e poses.

### HU-5: Importar e persistir clips
* **Como** artista, quero importar um GLB animado e continuar editando seus clips após salvar o projeto.
* **Dado:** arquivo GLB válido com múltiplas actions.
* **Quando:** uso `Arquivo > Importar`, salvo `.caligo` e reabro.
* **Então:** lista, nomes, canais auxiliares/TRS/morph weights, targets, range/FPS e action ativa continuam disponíveis após salvar/reabrir; erro de import anuncia causa e recuperação, não adiciona objetos nem apaga trabalho existente, e permite tentar novamente.

### HU-6: Preview de morphs animados
* **Como** artista, quero ver os morph targets animados no scrub e playback sem misturá-los entre actions.
* **Dado:** mesh com morph targets e duas actions, sendo uma com canal `weights`.
* **Quando:** seleciono essa action e scrub/play em quadro com weights conhecidos; depois seleciono a outra action.
* **Então:** vértices renderizados correspondem à soma de deltas pelos weights avaliados; scrub/play atualiza o preview imediatamente. Ao selecionar action sem track `weights`, preview restaura `Mesh.morphWeights` base; ao voltar à primeira, seus weights animados permanecem intactos.

### Estados e acessibilidade
* Seletor mostra nome e range/FPS; ação ativa altera somente preview/edição. Nova ação abre entrada de nome com validação; nome deve ser não vazio e único por armature. Em vazio/duplicado, exibir mensagem acessível, manter texto digitado e foco no campo para correção.
* Sem armature: controles ausentes. Sem ações: CTA “Criar ação”, play e inserir key desabilitados. Ação vazia existente: indicar “Ação vazia”; inserir key funciona com osso selecionado. Sem osso selecionado, inserir key desabilitado.
* Enquanto playback roda, play vira pause; scrub atualiza pose imediatamente. “Inserir chave” retorna feedback visível e atualiza só key do osso/canal selecionado na action/frame ativos.
* Acessibilidade: role/state/label semânticos; Tab/Shift+Tab e Enter/Space operam seletor/play/timeline/osso/key; foco visível; contraste >=4.5:1 em texto e >=3:1 em controles. Leitor de tela anuncia action ativa, mudança de quadro, progresso (`ProgressBar`, polite) e erro (`Alert`, assertive).
* Import mantém `Arquivo > Importar`; `importState` mostra progresso no overlay existente, bloqueia controles e anuncia status até sucesso/erro. `importRunning` rejeita repetição. Export análogo: overlay “Exportando…”, bloqueio e snackbar acessível em novo disparo.
* Erros distinguem mesh ausente, modifier topológico incompatível, dado inválido (campo/valor/limite) e I/O; alerta/snackbar acessível explica correção. Falha não muda projeto nem destino anterior.

---

## 3. Desenho Técnico e Alternativas

* Contratos: `RigNode{name,parent,bindTRS,jointIndex,objectIndex}` inclui joints e nós mesh auxiliares; `Bone.nodeIndex` aponta ao joint. `AnimationAction{name,frameStart,frameEnd,fps,tracks}` contém `AnimationTrack{nodeIndex,path,interpolation,keys}`. `AnimationKey{frame,vector,quaternion,weights[]}` usa vector em translation/scale, quaternion em rotation e vetor weights no nó mesh; `Armature` mantém nodes/actions/activeAction. `Mesh.morphTargets[{name,positionDeltas[vertex],normalDeltas[vertex]}]` é ordenado; `Mesh.morphWeights[target]` guarda defaults. TANGENT morph não suportado falha explicitamente.
* APIs: `CreateArmatureAction(index,name)->actionIndex|-1` cria/ativa action vazia (`1..120`, 24 FPS), nome trim ASCII não vazio/único por igualdade exata. `SetActiveArmatureAction(index,actionIndex)->bool`. `InsertBoneKeyframe(index,bone,frame)->bool` falha sem ação ativa/osso válido; clampa frame e upserta no `activeAction` tracks translation/rotation/scale. Com `hasSkinMatrices`, translation vem de `inverse(parentWorldPose)*bone.head` (root usa head), rotation/scale de `localRotation/localScale`; não usa `localPosition`, que pode estar desatualizado após `SetBoneTransform`. Sem skin matrices, forma world TRS de `head`, `qAlign(+Y,normalize(tail-head))*qEuler(rotation)`, `scale` e converte via inverse parent world; root usa world. Parent world é a pose atual parent-first. Matriz singular ou valor não finito falha sem mutação. Substitui key same frame/path; preserva interpolation ou usa LINEAR; quat normalizado; não toca legacy keys nem weights.
* Anaconda: 19 actions/34 joints/27 nós auxiliares; Needles: 1 action/162 joints/2 canais morph weights/3 targets cada. Nós auxiliares não viram ossos visuais nem recebem pesos. `skin.joints` usa `jointIndex>=0`; channels TRS/weights apontam qualquer `RigNode` válido.
* `Mesh` guarda morph targets ordenados, deltas POSITION/NORMAL por vértice e pesos padrão. Track `path=weights` referencia `RigNode.objectIndex`, tem vetor de dimensão igual ao número de targets do objeto e interpola cada componente com LINEAR/STEP. Avaliação aplica deltas antes do skinning; import/export preserva ordem/alvos/canais; sem editor manual de morph neste incremento.
* Persistência/migração: writer v12 acrescenta no bloco de cada Mesh `targetCount`, nome e arrays float de position/normal delta (cada array vazio ou `vertexCount`), `morphWeightCount==targetCount`, pesos default e `ArmatureBinding{armatureIndex,meshBindWorld,skinJointOrder,inverseBind[]}` quando vinculado; também nodes/actions/activeAction. Leitor v1–v11 inicializa morph arrays/weights e binding mesh vazio; formato anterior permanece byte-compatible. Leitor v12 valida limites/tamanhos/finitude antes de alocar e falha sem substituir cena. Tracks antigos migram para action `Action`; metadata válida e keys copiadas. Em v10/v11 com `hasSkinMatrices`, translation antiga é preservada numericamente e interpretada como local, pois o importador glTF armazenava local TRS; o formato não identifica keys manuais antigas que armazenaram `bone.head` em espaço da armature, portanto não há conversão segura automática. Quaternion usa `hasQuaternion` se finito/norma >1e-8; caso contrário converte Euler para quat normalizado. Metadata inválida usa defaults v11 (1,max(120,última key),24), sem descartar keys válidas.
* Bind nativo: montar `worldBind` em armature-space com origem `head`, quat `qAlign(+Y,normalize(tail-head)) * qEuler(rotation)` e `scale`; local=`inverse(parentWorldBind)*worldBind`, roots usam world bind. Para cada mesh vinculada, armazenar `meshBindWorld` e `inverseBind[j]=inverse(jointWorldBind[j])*meshBindWorld` em `ArmatureBinding` do objeto mesh (nunca em `Bone`, pois várias meshes podem ter binds distintos).
* `ArmatureBinding` mantém índice da armature, bind matrix da mesh e inverseBind por `skinJointOrder`. Matriz singular, head/tail degenerado ou escala zero rejeitam sem mudar objeto, pesos ou undo.
* Invariante por mesh: `inverse(meshWorldBind) * jointWorld(t) * inverseBind[j]` coincide com deformação atual; no bind é identidade. Export skinned usa mesh base sem armature skinning. Se mesh tiver modifier habilitado, falhar com instrução para aplicar/desabilitar antes do export; não assar geometria nem perder correspondência morph/weights.
* Exportar `JOINTS_0`/`WEIGHTS_0` por vértice de cada primitiva: até 4 pesos positivos maiores, renormalizados; índice sempre dentro de `skin.joints`. Cada mesh tem binding/inverseBind próprio. Exportar morph `targets` e canais TRS/weights de todas as actions.
* Tempo exportado: `time=(frame-frameStart)/fps`; `animation.extras.caligo={fps,frameStart,frameEnd}` restaura timeline Caligo. Import com extras valida FPS/frame range e restaura quadros. Sem extras, fixar FPS=120, frameStart=1 e quadro=`1+round(time*120)`; erro temporal máximo <=1/240s. Tempos distintos que colidem no mesmo canal rejeitam o clip; canais TRS diferentes do mesmo nó podem compartilhar tempos.
* Samples com interpolation `LINEAR` usam lerp/slerp; `STEP` mantém o valor anterior até a próxima key. Avaliador e preview respeitam o modo por canal. `CUBICSPLINE` falha a importação daquele arquivo com mensagem explícita; nunca ignorar canais nem converter em silêncio.
* Limites de entrada antes de alocar: `ReadWholeFile` consulta tamanho e rejeita >256 MiB antes de `resize`; GLB <=256 MiB, JSON <=32 MiB, BIN/data URI agregado <=224 MiB; depth <=128, nós glTF <=8192, valores <=250000, membros/elementos <=500000, parser allocation budget <=128 MiB. Checked-add do custo lógico antes de crescer array/map/string (`sizeof(JValue)`, capacidade nova, 128 bytes/membro unordered_map, bytes key/string + NUL); excesso rejeitado antes da alocação. Máximo aceito se válido; max+1 rejeitado. Toda URI externa de recurso (buffer/image, absoluta/relativa/traversal) rejeitada; só `data:`/BIN interno, nunca abrir path do arquivo.
* Limites de animação: frame `[1,1000000]`, FPS `[1,120]`, <=8192 RigNodes, <=4096 joints/skin, <=1024 actions, <=32 morph targets/mesh, <=100000 keys/canal e <=1000000 keys totais. Antes de materializar, soma checked de morph payload expandido (vertices × bytes POSITION/NORMAL por alvo presente + morphWeights) <=128 MiB no staging total, mesmo para accessors compartilhados. Morph weights são finitos; validar finitude da pose antes de publicar.
* Saída GLB <= `UINT32_MAX` e 256 MiB; memory budget 0 desabilita o limite configurável, não os limites absolutos. Caso configurado, validar `EstimateStateBytes() <= budget` antes de subtrair e `stagingPeak <= budget - EstimateStateBytes()`; contabilizar JSON/BIN/accessors/staging antes de crescer.
* Import: parse/validar arquivo e montar objetos/actions/buffers em staging separado; só anexar após sucesso. Commit reserva capacidade dos vetores afetados antes de mover; exceção faz rollback de tamanhos/estado/undo. Fault injection apenas em build de teste simula `bad_alloc` durante parse, staging e commit.
* Export: temporário no diretório destino, verificar flush/close e substituir por rename atômico; falha preserva cena e destino anterior.
* **Alternativa descartada:** exportar somente a pose corrente; não atende ao contrato de animação nem à interoperabilidade.

---

## 4. Segurança e Retrocompatibilidade

* **Superfície:** arquivos glTF/GLB e projetos locais; sem rede, credenciais, execução de código ou dependência runtime.
* **V3/V6:** validar paths/interpolation, índices, finitude/ranges/contagens; `strtod` rejeita ERANGE/!finite (`1e999`). Cada conversão JSON→inteiro exige finito, integral e range representável antes do cast. Checked add/multiply em file size, lengths, offsets, stride, morph bytes e frames antes de reservar. Mensagem informa campo, valor e limite.
* **R2/R4:** parse, image assets, objetos e ações ficam em staging; nem `AddImageAsset` nem cena/undo mutam até sucesso integral. Falha de parse/alocação/commit preserva objetos, assets, seleção e undo. Export temporário + rename mantém destino anterior em falha.
* **R5:** import/export concorrentes bloqueados pelas guards `EditorViewModel.importFromUri`/`exportModel`; UI anuncia progresso até término e não duplica operação.

| Vetor | Aplicabilidade e controle |
|---|---|
| V1/V2/V4 | N/A: sem auth, identidade, sessão ou operação remota |
| V3 | JSON/glTF: schema, índices, paths, finitude, casts inteiros e semântica |
| V5 | URI buffer/image: negar qualquer abertura externa; aceitar apenas BIN/data URI allowlisted |
| V6 | Limites pré-alocação, parser/morph budget, checked arithmetic, staging e rollback |
| V7 | GH Actions fixadas por SHA completo; Blender de teste baixado no CI com versão e SHA256 oficial; nenhum é dependência runtime |

* **R2:** `core/src/io.cpp` recebe glTF/GLB e referências a imagens; negar caminhos externos e testar parsing/transação hostis.
* **R4:** `core/src/scene.cpp`/`io.cpp` persistem morphs/actions; fixtures independentes v1–v11 migram a v12 sem perda de malha/keys.
* **R5:** `EditorViewModel` protege import/export; UI bloqueia repetição e mantém progresso/estado observável até sucesso/erro.

---

## 5. Plano de Arquivos

1. `core/include/caligo/scene.hpp`, `core/src/scene.cpp` e `core/src/io.cpp` (`[Modificar]` — `[ARCH]`): contratos RigNode/AnimationAction/ArmatureBinding, API de clip, bind por mesh, serialização v12 e migração v1–v11.
2. `core/src/modifiers.cpp` (`[Modificar]` — `[ARCH]`): avaliação parent-first, bind/skinning e LINEAR/STEP por canal.
3. `core/src/io.cpp` (`[Modificar]` — `[SEC]`): staging transacional de import, caps/checked arithmetic, GLB com actions e escrita temporária atômica.
4. `core/include/caligo/mesh.hpp`, `core/jni/jni_bridge.cpp` e `app/src/main/java/me/kizuristudio/caligomodeler/{NativeBridge.kt,Models.kt,EditorViewModel.kt,Renderer.kt,Sidebar.kt,EditorScreen.kt}` (`[Modificar]` — `[ARCH|UX]`): estrutura/persistência/JSON dos morph targets; avaliar/renderizar preview morph ativo; APIs de action, seletor, estados, key insertion e playback; manter guards/progresso atuais.
5. `.github/workflows/android.yml` (`[Modificar]`), `app/build.gradle.kts` (`[Modificar]` — `[TEST]`) e `core/tests/validate_ci_policy.py` (`[Criar]` — `[SEC|TEST]`): Gradle declara `AndroidJUnitRunner`, `androidx.test:runner:1.6.2`, `androidx.test.ext:junit:1.2.1`, Compose `ui-test-junit4` e debug `ui-test-manifest`. Job build `contents: read`, checkout `persist-credentials:false`; host gera fixture, valida Blender e roda gates API34. Publicação isolada em job condicionado a push main, baixa APK artifact e tem apenas `contents:write`. Step Python valida XML `tests>0` e executa `python3 core/tests/validate_ci_policy.py --self-test .github/workflows/android.yml`: workflow atual deve sair 0; cada mutante deve primeiro passar parse YAML (Ruby Psych da imagem Ubuntu) e, então, falhar pela regra exata, usando códigos distintos para pin, credencial checkout, permissões e localização/condição de publicação. Allowlist exige igualdade dos pins documentados. Mutantes cobrem tag e SHA aleatório, remoção de `persist-credentials:false`, write global/job build, upload de release movido para build e condição main removida. Nenhum build Android local.
   * URLs/checksums: Blender `https://download.blender.org/release/Blender4.0/blender-4.0.2-linux-x64.tar.xz`, SHA256 `5583a5588736da8858c522ef17fff5d73be59c47a6fe91ad29c6f3263e22086a`.
   * Pin por commit: checkout `fbc6f3992d24b796d5a048ff273f7fcc4a7b6c09`; setup-java `b6effb05e454b25005698d916606bdc6ffcbf961`; upload-artifact `ea165f8d65b6e75b540449e92b4886f43607fa02`; download-artifact `d3f86a106a0bac45b974a628896c90dbdf5c8093`; emulator runner `a421e43855164a8197daf9d8d40fe71c6996bb0d`.
6. `app/src/androidTest/java/me/kizuristudio/caligomodeler/ActionPanelTest.kt` (`[Criar]` — `[TEST]`): testar estado vazio, criar/selecionar ação, nome vazio/duplicado (texto/foco preservados), play/key/morph preview e falha de import com alerta acessível e recuperação sem mutação; validar semântica e interações de teclado.
7. `core/tests/test_core.cpp` (`[Modificar]` — `[TEST]`): migração v1–v12, bind, morph targets, actions/canais, negativos e round-trip; fixtures GLB pequenos inline, determinísticos e sem Downloads.
8. `core/tests/validate_glb_blender.py` (`[Criar]` — `[TEST]`): validar GLB de fixture no Blender 4.0.2 (actions, bones, weights, key times e vértice avaliado).
9. `docs/ROADMAP.md` (`[Modificar]` — `[ARCH]`): comprovar somente este incremento após gates; demais itens da Fase 9 seguem pendentes.

---

## 6. Plano de Testes (`N1`–`N5`)

* **N1:** core `-Wall -Wextra -Wpedantic`; `cmake -S core -B /tmp/opencode/caligo-core-build -DCALIGO_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build /tmp/opencode/caligo-core-build -j2`. Android CI pin `ReactiveCircus/android-emulator-runner@a421e43855164a8197daf9d8d40fe71c6996bb0d` (`api-level:34`, `arch:x86_64`, `profile:pixel_2`) habilita KVM antes do runner, executa lint/connected tests/assemble e exige XML `tests>0`. Nunca rodar build Android local.
* **N2:** `/tmp/opencode/caligo-core-build/caligo_tests`; fixture `MakeBox(2,2,2)`, origem zero, giro Z 0° frame 1 e 90° frame 25: vértice inicial `(-1,0,-1)`, no frame 13 esperado `(-√2/2,-√2/2,-1)` ±1e-4.
* **N3:** round-trip fixture inclui morph POSITION/NORMAL deltas/weights, actions/nodes/joints/parent graph/frames/FPS/LINEAR/STEP e vértices bind/midpoint. `CALIGO_TEST_GLTF_OUT=/tmp/opencode/caligo-animation-roundtrip.glb /tmp/opencode/caligo-core-build/caligo_tests` grava fixture determinística; fixtures `.caligo` independentes v1–v11 (incluindo v9–v11) salvam/reabrem em v12 com asserts de dados migrados. Smoke Anaconda/Needles obrigatório; CI não usa Downloads.
* **N4:** UI Compose instrumentada em emulator API34/x86_64 valida states/semantics/R5/morph preview. O step host gera GLB por `CALIGO_TEST_GLTF_OUT=... ./build-host/caligo_tests`; Blender oficial 4.0.2 é baixado no URL documentado e verificado com SHA256 fixo antes de extrair; versão é assertada e `validate_glb_blender.py` executado contra o fixture. Script exige Walk/Idle, dois bones, morph target/weights, JOINTS/WEIGHTS, key times 0/1s e vértice/morph midpoint ±1e-4. APK dev somente via CI após push autorizado.
* **N5:** GLB max/max+1 com assert antes de `resize`; caps/parser budget; morph targets 32/33 e payload expandido 128 MiB/+1 com accessors repetidos; URI externa; paths/interpolation; `NaN`/`Inf`/`1e999`; inteiros fracionários/out-of-range; arithmetic overflow. `bad_alloc` parse/staging/commit incluindo image assets; conferir objetos/assets/seleção/undo. `python3 core/tests/validate_ci_policy.py --self-test .github/workflows/android.yml`: original YAML válido + política correta retorna 0; cada mutação sintaticamente válida deve retornar código esperado: YAML inválido 2; pin 10; checkout 11; permissões 12; publish dentro do build 13; publish sem condição main 14. YAML inválido em mutante é falha do self-test, não resultado negativo aceitável. Parse usa Ruby Psych disponível na imagem Ubuntu; allowlist compara cada `uses:` ao SHA aprovado, não só formato 40 hex. Cobrir também frame/FPS/action/key, CUBICSPLINE, singular, rename/destino byte-a-byte e `git diff --check`.

| ID | Nível | Cenário | HU/Vetor | Aserção exata |
|---|---|---|---|---|
| T1 | N2 | Bind hierárquico; duas meshes com transforms diferentes | HU-4/R2 | Bind estável por mesh; filho segue pai; singular falha sem mutação |
| T2 | N3 | Round-trip FPS=30/start=10, keys 10/40 | HU-4 | Actions/frames iguais; duração 1s; vértice midpoint ±1e-4 |
| T3 | N3 | Fixtures Anaconda-like 19/34/27 e Needles-like 1/162/2 weights/3 targets | HU-4/HU-5 | Counts exatos; clips separados; morph weights reproduzidos |
| T4 | N3/R4 | Fixture independente `.caligo` v1–v11; v10/v11 incluem translation importada local e key manual ambígua; salvar/reabrir v12 | R4 | v1–v9 sem rig/morphs; v10/v11 migram Action/keys/TRS/range/FPS; ambos os valores legacy de translation ficam numericamente idênticos (igualdade exata), inclusive key manual ambígua, sem conversão; v11 preserva bind e quaternion válido, inválido deriva de Euler; metadata inválida usa `(1,max(120,lastKey),24)` |
| T5 | N5 | URI buffer/image absoluta/relativa/traversal; paths/interpolation inválidos; NaN/Inf/1e999; inteiro fracionário/out-of-range | V3/V5 | Rejeita antes de abrir path/cast/commit; cena/assets intactos |
| T6 | N5 | GLB max/max+1 com contador; JSON/BIN/data/depth/values/members/parser budget | V6 | Max válido aceito; max+1/over-budget rejeitados antes de alocar |
| T7 | N5 | Morph payload 128 MiB/+1 com accessor repetido; overflow count×stride/offset+length/total/time×FPS | V3/V6 | Excesso/overflow rejeitados antes de reserva/cast; estado intacto |
| T8 | N5 | `bad_alloc` parse/staging/commit após preparar image asset | R2 | Import falha; objetos, assets, seleção e undo permanecem iguais |
| T9 | N5 | Morph targets 32/33 e key/canal/frame/action excedente | HU-5/V6 | 32 aceitos; 33 pré-commit rejeitado; demais falham sem alocação parcial |
| T10 | N2/N3 | STEP e canais TRS em tempos diferentes do mesmo node | HU-3 | STEP mantém valor anterior; canais coexistem; colisão rejeita só canal duplicado |
| T11 | N4 | Toques repetidos em import/export durante operação | HU-5/R5 | Uma chamada efetiva; controles bloqueados; progresso/status anunciado |
| T12 | N4 | Selecionar action A/B, editar B e retornar A | HU-2 | B muda; A intacta; preview segue B ativa |
| T13 | N4 | Playback cruza frameEnd; checar semantics/foco/contraste | HU-3 | Loop retorna frameStart; foco/contraste/labels/anúncios passam |
| T14 | N4 | CI gera fixture, exige XML Compose `tests>0`, baixa Blender 4.0.2 e confere SHA/version | HU-4/V7 | Gates obrigatórios; Walk/Idle, bones, morphs, weights, tempos/vértices esperados |
| T15 | N3 | Import GLB, salvar `.caligo`, reabrir | HU-5/R4 | Ações/canais/range/FPS/activeAction iguais; import inválido não muda estado |
| T16 | N4 | APK do CI em Anaconda/Needles | HU-4 | Usuário valida seleção, bind, playback, export/reimport em device/ferramenta externa |
| T17 | N2/N4 | Vertex base `(0,0,0)`, morph delta `(0,2,0)`, default weight 0; A weights f1=0/f25=1, B sem canal; scrub/play f13/f25 e alternar actions | HU-3/HU-6 | Scrub e playback A: f13 y=1, f25 y=2; B y=0; voltar a A mantém keys/valores |
| T18 | N5/V7 | `--self-test`: fixture real + mutantes `uses` em tag e SHA de 40 hex não aprovado | V7 | Fixture e mutantes passam parse YAML; original exit 0; tag/SHA não aprovado retorna 10 (não basta 40 hex) |
| T19 | N4 | Armature sem actions; criar ação, nome vazio/duplicado e seleção | HU-1 | CTA e controles corretos; inválido mantém texto/foco e lista sem alteração; válido cria/ativa action |
| T20 | N4 | Import inválido após carregar projeto existente | HU-5/R2 | Alerta acessível com recuperação; projeto/seleção intactos; novo import pode ser iniciado |
| T21 | N5/V7 | `--self-test`: mutantes YAML removem checkout `persist-credentials:false`, adicionam write global/job build, movem release upload para build ou removem condição `push main` | V7 | Todos mutantes passam parse YAML; original exit 0; checkout retorna 11, write retorna 12, publish no build 13, publish sem condição 14; `contents:write` apenas no job publish condicionado a main |
