package me.kizuristudio.caligomodeler

import android.content.Context
import android.opengl.GLSurfaceView
import android.os.Handler
import android.os.Looper
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.Slider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.pointerInteropFilter
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.ProgressBarRangeInfo
import androidx.compose.ui.semantics.progressBarRangeInfo
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.compose.foundation.verticalScroll
import androidx.compose.ui.window.Dialog
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import kotlinx.coroutines.delay
import kotlin.math.abs
import kotlin.math.hypot
import kotlin.math.roundToInt

enum class ValueOp {
    EXTRUDE, EXTRUDE_INDIVIDUAL, INSET, INSET_REGION, BEVEL, SPIN, LOOPCUT, SOLIDIFY, MERGE, PROPORTIONAL,
    INFLATE, RESIZE, EXTRUDE_ALONG, INSET_DEPTH, SPIN_EX, LOOPCUT_EX, SLIDE, BRIDGE_FACES, BRIDGE_LOOPS,
    VERTEX_OP, RIP, SELECT_SIMILAR, SELECT_SIDES, REMOVE_DOUBLES, REMOVE_DEGENERATE, BISECT_PLANE, CURSOR_3D,
    KNIFE_PROJECT
}

@Composable
fun EditorScreen(vm: EditorViewModel) {
    var showSplash by remember { mutableStateOf(true) }
    var marquee by remember { mutableStateOf<MarqueeRect?>(null) }
    var showAbout by remember { mutableStateOf(false) }
    var showHelp by remember { mutableStateOf(false) }
    var showManual by remember { mutableStateOf(false) }
    var showUpdate by remember { mutableStateOf(false) }
    var showExportPng by remember { mutableStateOf(false) }
    var confirmNew by remember { mutableStateOf(false) }
    var opDialog by remember { mutableStateOf<ValueOp?>(null) }
    var transformDialog by remember { mutableStateOf(false) }
    var extrudeValue by remember { mutableFloatStateOf(0.25f) }
    var insetValue by remember { mutableFloatStateOf(0.12f) }
    var bevelValue by remember { mutableFloatStateOf(0.08f) }
    var bevelSegments by remember { mutableIntStateOf(2) }
    var extrudeIndividualValue by remember { mutableFloatStateOf(0.25f) }
    var insetRegionValue by remember { mutableFloatStateOf(0.1f) }
    var spinAxis by remember { mutableIntStateOf(1) }
    var spinAngle by remember { mutableFloatStateOf(180f) }
    var spinSteps by remember { mutableIntStateOf(12) }
    var solidifyValue by remember { mutableFloatStateOf(0.1f) }
    var mergeValue by remember { mutableFloatStateOf(0.02f) }
    var inflateValue by remember { mutableFloatStateOf(0.06f) }
    var bevelProfile by remember { mutableFloatStateOf(0.5f) }
    var bevelPercent by remember { mutableFloatStateOf(0f) }
    var bevelAngle by remember { mutableFloatStateOf(0f) }

    val context = LocalContext.current
    val prefs = remember {
        context.getSharedPreferences("caligo_ui", Context.MODE_PRIVATE)
    }
    var panelWidth by remember { mutableFloatStateOf(prefs.getFloat("panel_width", 262f)) }
    var panelOpen by remember { mutableStateOf(prefs.getBoolean("panel_open", true)) }
    var splitFraction by remember { mutableFloatStateOf(prefs.getFloat("split_fraction", 0.36f)) }
    var dragStartWidth by remember { mutableFloatStateOf(panelWidth) }
    var panelHeightPx by remember { mutableIntStateOf(1) }
    val density = LocalDensity.current.density

    LaunchedEffect(panelWidth, panelOpen, splitFraction) {
        prefs.edit()
            .putFloat("panel_width", panelWidth)
            .putBoolean("panel_open", panelOpen)
            .putFloat("split_fraction", splitFraction)
            .apply()
    }

    val importLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.OpenDocument()
    ) { uri ->
        if (uri != null) vm.importFromUri(uri)
    }

    LaunchedEffect(vm.snackbar) {
        if (vm.snackbar != null) {
            delay(2800)
            vm.dismissSnackbar()
        }
    }

    LaunchedEffect(vm.animationPlaying) {
        while (vm.animationPlaying) {
            val armature = vm.scene.objects.getOrNull(vm.scene.active)?.takeIf { it.isArmature }
                ?: vm.scene.objects.firstOrNull { it.isArmature }
            if (armature == null || armature.activeAction !in armature.actions.indices || armature.frameEnd <= armature.frameStart) {
                vm.stopAnimationPlayback()
                break
            }
            val next = if (armature.currentFrame >= armature.frameEnd) {
                armature.frameStart
            } else {
                armature.currentFrame + 1
            }
            vm.advanceAnimationFrameAt(next)
            delay((1000f / armature.fps.coerceIn(1f, 120f)).toLong().coerceAtLeast(8L))
        }
    }

    val openUpdates: () -> Unit = {
        showUpdate = true
        vm.checkForUpdates(false)
    }
    val openExportPng: () -> Unit = { showExportPng = true }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Kz.Ink)
    ) {
        Column(modifier = Modifier.fillMaxSize()) {
            MenuBar(
                vm = vm,
                onNewProject = { confirmNew = true },
                onImport = { importLauncher.launch(arrayOf("*/*")) },
                onAbout = { showAbout = true },
                onHelp = { showHelp = true },
                onManual = { showManual = true },
                onUpdates = openUpdates,
                onExportPng = openExportPng,
                onOpenOp = { opDialog = it }
            )
            HDivider()
            BoxWithConstraints(
                modifier = Modifier
                    .fillMaxWidth()
                    .weight(1f)
            ) {
                val minPanelWidth = 200f
                val maxPanelWidth = (maxWidth.value - 40f - 150f).coerceAtLeast(minPanelWidth).coerceAtMost(420f)
                val shownWidth = panelWidth.coerceIn(minPanelWidth, maxPanelWidth)
                val safeSplit = splitFraction.coerceIn(0.15f, 0.8f)
                Row(modifier = Modifier.fillMaxSize()) {
                    ToolRail(vm = vm, onOpenOp = { opDialog = it })
                    BoxWithConstraints(
                        modifier = Modifier
                            .weight(1f)
                            .fillMaxHeight()
                            .background(Kz.Viewport)
                    ) {
                        val compactHeader = maxWidth < 420.dp
                        Viewport(vm = vm, onMarquee = { marquee = it })

                        ViewHeader(
                            vm = vm,
                            onOpenOp = { opDialog = it },
                            onOpenKeypad = { transformDialog = true },
                            compact = compactHeader,
                            modifier = Modifier
                                .align(Alignment.TopStart)
                                .padding(8.dp)
                        )

                        NavControls(
                            vm = vm,
                            modifier = Modifier
                                .align(Alignment.TopEnd)
                                .padding(8.dp)
                        )

                        if (vm.uvEditorVisible) {
                            UVEditorPanel(
                                vm = vm,
                                modifier = Modifier
                                    .align(Alignment.CenterStart)
                                    .padding(start = 8.dp, top = 46.dp, bottom = 30.dp)
                                    .fillMaxHeight()
                                    .fillMaxWidth(0.48f)
                            )
                        }

                        if (vm.paintMode) {
                            ViewHint(
                                text = "Pintura: arraste na malha · dois dedos giram, movem e aproximam",
                                modifier = Modifier
                                    .align(Alignment.BottomCenter)
                                    .padding(bottom = 62.dp)
                            )
                        } else if (vm.sculptMode) {
                            ViewHint(
                                text = "Esculpir: arraste na malha · dois dedos giram, movem e aproximam",
                                modifier = Modifier
                                    .align(Alignment.BottomCenter)
                                    .padding(bottom = 62.dp)
                            )
                        } else if (vm.knifeArmed) {
                            ViewHint(
                                text = "Faca: toque para marcar pontos · Concluir no topo · 2 dedos giram e movem",
                                modifier = Modifier
                                    .align(Alignment.BottomCenter)
                                    .padding(bottom = 62.dp)
                            )
                        } else if (vm.cursorPickArmed) {
                            ViewHint(
                                text = "Cursor 3D: toque em um ponto magnético",
                                modifier = Modifier
                                    .align(Alignment.BottomCenter)
                                    .padding(bottom = 62.dp)
                            )
                        } else if (vm.bisectArmed) {
                            ViewHint(
                                text = "Cortar: arraste uma linha sobre a malha",
                                modifier = Modifier
                                    .align(Alignment.BottomCenter)
                                    .padding(bottom = 62.dp)
                            )
                        } else if (vm.loopArmed) {
                            ViewHint(
                                text = "Loop cut: toque em uma aresta",
                                modifier = Modifier
                                    .align(Alignment.BottomCenter)
                                    .padding(bottom = 62.dp)
                            )
                        } else if (vm.marqueeArmed && vm.tool == TOOL_SELECT) {
                            ViewHint(
                                text = "Caixa: arraste para marcar",
                                modifier = Modifier
                                    .align(Alignment.BottomCenter)
                                    .padding(bottom = 62.dp)
                            )
                        }

                        marquee?.let { rect ->
                            if (vm.bisectArmed) {
                                CutLineOverlay(
                                    line = rect,
                                    modifier = Modifier.matchParentSize()
                                )
                            } else {
                                MarqueeOverlay(
                                    rect = rect,
                                    modifier = Modifier.matchParentSize()
                                )
                            }
                        }

                        if (vm.scene.knifeActive && vm.scene.knifePoints.size >= 2) {
                            KnifeOverlay(
                                points = vm.scene.knifePoints,
                                modifier = Modifier.matchParentSize()
                            )
                        }

                        Text(
                            text = "${vm.scene.stats.verts} V  ${vm.scene.stats.edges} A  ${vm.scene.stats.faces} F  ${vm.scene.stats.tris} T",
                            style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
                            color = Kz.PaperDim,
                            modifier = Modifier
                                .align(Alignment.BottomStart)
                                .padding(8.dp)
                                .background(Kz.Ink.copy(alpha = 0.45f), FlatShape)
                                .padding(horizontal = 5.dp, vertical = 3.dp)
                        )

                        vm.liveTransform?.let { live ->
                            Text(
                                text = live,
                                style = MaterialTheme.typography.labelMedium.copy(
                                    fontFamily = PlexMono,
                                    fontWeight = FontWeight.SemiBold
                                ),
                                color = Kz.Ember,
                                modifier = Modifier
                                    .align(Alignment.BottomCenter)
                                    .padding(bottom = 62.dp)
                                    .background(Kz.Ink.copy(alpha = 0.92f), FlatShape)
                                    .border(1.dp, Kz.BorderStrong, FlatShape)
                                    .padding(horizontal = 10.dp, vertical = 5.dp)
                            )
                        }

                        val modeText = if (vm.paintMode) {
                            "Pintura"
                        } else if (vm.sculptMode) {
                            "Esculpir"
                        } else {
                            MODE_NAMES.getOrElse(vm.scene.mode) { "" }
                        }
                        val selectionText = if (vm.paintMode) {
                            val domain = PAINT_DOMAIN_NAMES.getOrElse(vm.paintDomain) { "Textura" }
                            if (vm.paintDomain == 0) {
                                "${PAINT_TOOL_NAMES.getOrElse(vm.paintTool) { "" }} · $domain"
                            } else {
                                domain
                            }
                        } else if (vm.sculptMode) {
                            "Pincel ${SCULPT_BRUSH_NAMES.getOrElse(vm.sculptBrush) { "" }}"
                        } else if (vm.scene.mode == MODE_OBJECT) {
                            if (vm.scene.active >= 0) "1 objeto ativo" else "Nenhum objeto"
                        } else {
                            "${vm.scene.selected} selecionados"
                        }
                        Text(
                            text = "${vm.viewLabel} · $modeText · $selectionText" + if (vm.snapEnabled) " · Snap" else "",
                            style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
                            color = Kz.PaperDim,
                            modifier = Modifier
                                .align(Alignment.BottomEnd)
                                .padding(8.dp)
                                .background(Kz.Ink.copy(alpha = 0.45f), FlatShape)
                                .padding(horizontal = 5.dp, vertical = 3.dp)
                        )

                        vm.snackbar?.let { message ->
                            Text(
                                text = message,
                                style = MaterialTheme.typography.bodySmall,
                                color = Kz.Paper,
                                textAlign = TextAlign.Center,
                                maxLines = 2,
                                modifier = Modifier
                                    .align(Alignment.BottomCenter)
                                    .padding(start = 12.dp, end = 12.dp, bottom = 34.dp)
                                    .background(Kz.Panel.copy(alpha = 0.96f), FlatShape)
                                    .border(1.dp, Kz.BorderStrong, FlatShape)
                                    .padding(horizontal = 12.dp, vertical = 7.dp)
                                    .semantics { liveRegion = LiveRegionMode.Assertive }
                            )
                        }
                    }

                    SidebarHandle(
                        open = panelOpen,
                        onToggle = { panelOpen = !panelOpen },
                        onDragStart = { dragStartWidth = panelWidth },
                        onDrag = { totalDx ->
                            if (panelOpen) {
                                panelWidth = (dragStartWidth - totalDx / density)
                                    .coerceIn(minPanelWidth, maxPanelWidth)
                            }
                        },
                        onDragEnd = { totalDx ->
                            if (panelOpen) {
                                val raw = dragStartWidth - totalDx / density
                                if (raw < minPanelWidth - 12f) {
                                    panelOpen = false
                                } else {
                                    panelWidth = raw.coerceIn(minPanelWidth, maxPanelWidth)
                                }
                            } else if (totalDx < -16f) {
                                panelOpen = true
                            }
                        },
                        modifier = Modifier.fillMaxHeight()
                    )

                    if (panelOpen) {
                        Column(
                            modifier = Modifier
                                .width(shownWidth.dp)
                                .fillMaxHeight()
                                .onSizeChanged { panelHeightPx = it.height.coerceAtLeast(1) }
                        ) {
                            OutlinerPanel(
                                vm = vm,
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .weight(safeSplit)
                            )
                            SplitHandle(
                                onDrag = { dyPx ->
                                    splitFraction = (splitFraction + dyPx / panelHeightPx.toFloat())
                                        .coerceIn(0.15f, 0.8f)
                                },
                                modifier = Modifier.fillMaxWidth()
                            )
                            PropertiesPanel(
                                vm = vm,
                                onImport = { importLauncher.launch(arrayOf("*/*")) },
                                onAbout = { showAbout = true },
                                onHelp = { showHelp = true },
                                onManual = { showManual = true },
                                onUpdates = openUpdates,
                                onExportPng = openExportPng,
                                onOpenOp = { opDialog = it },
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .weight(1f - safeSplit)
                            )
                        }
                    }
                }
            }
            HDivider()
            AnimationTimeline(vm = vm)
            StatusBar(vm = vm)
        }

        val busy = vm.importState ?: vm.exportState
        if (busy != null) {
            ImportOverlay(text = busy)
        }

        if (showSplash) {
            StartupSplash(
                onFinished = {
                    showSplash = false
                    vm.consumeStartupMessage()?.let { vm.showMessage(it) }
                    vm.checkForUpdates(silent = true)
                }
            )
        }
    }

    if (showAbout) {
        AboutDialog(
            onDismiss = { showAbout = false },
            onUpdates = {
                showAbout = false
                openUpdates()
            }
        )
    }
    if (showHelp) {
        HelpDialog(onDismiss = { showHelp = false })
    }
    if (showManual) {
        ManualDialog(onDismiss = { showManual = false })
    }
    if (showUpdate) {
        UpdateDialog(vm = vm, onDismiss = { showUpdate = false })
    }
    if (showExportPng) {
        ExportPngDialog(vm = vm, onDismiss = { showExportPng = false })
    }
    if (confirmNew) {
        KzAlert(
            title = "Novo projeto",
            text = if (vm.dirty) "O projeto atual tem alterações não salvas. Criar um novo projeto e descartar essas alterações?"
            else "Criar um novo projeto vazio?",
            confirmLabel = "Criar novo",
            onConfirm = {
                confirmNew = false
                vm.newDocument()
            },
            onDismiss = { confirmNew = false }
        )
    }

    opDialog?.let { op ->
        when (op) {
            ValueOp.EXTRUDE -> ValueParamDialog(
                title = "Extrudar",
                description = "Empurre as faces ou arestas selecionadas ao longo da normal.",
                label = "unid.",
                initial = extrudeValue,
                range = -2f..2f,
                onConfirm = { value ->
                    extrudeValue = if (value == 0f) extrudeValue else value
                    vm.extrude(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.INSET -> ValueParamDialog(
                title = "Inserir face",
                description = "Cria um anel interno nas faces selecionadas.",
                label = "unid.",
                initial = insetValue,
                range = 0.01f..0.45f,
                onConfirm = { value ->
                    insetValue = value
                    vm.inset(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.EXTRUDE_INDIVIDUAL -> ValueParamDialog(
                title = "Extrudar individual",
                description = "Cada face selecionada sobe na própria normal, separada das vizinhas.",
                label = "unid.",
                initial = extrudeIndividualValue,
                range = -2f..2f,
                onConfirm = { value ->
                    extrudeIndividualValue = value
                    vm.extrudeIndividual(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.INSET_REGION -> ValueParamDialog(
                title = "Inserir região",
                description = "Cria um anel apenas na borda externa da seleção de faces.",
                label = "unid.",
                initial = insetRegionValue,
                range = 0.01f..0.45f,
                onConfirm = { value ->
                    insetRegionValue = value
                    vm.insetRegion(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.BEVEL -> BevelDialog(
                initialWidth = bevelValue,
                initialSegments = bevelSegments,
                initialProfile = bevelProfile,
                initialPercent = bevelPercent,
                initialAngle = bevelAngle,
                onConfirm = { width, segments, profile, percent, angle ->
                    bevelValue = width
                    bevelSegments = segments
                    bevelProfile = profile
                    bevelPercent = percent
                    bevelAngle = angle
                    vm.bevelEx(width, segments, profile, percent, angle)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.SPIN -> SpinDialog(
                initialAxis = spinAxis,
                initialAngle = spinAngle,
                initialSteps = spinSteps,
                onConfirm = { axis, angle, steps ->
                    spinAxis = axis
                    spinAngle = angle
                    spinSteps = steps
                    vm.spin(axis, angle, steps)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.LOOPCUT -> ValueParamDialog(
                title = "Posição do loop",
                description = "Onde o corte atravessa as arestas, de 0 a 1.",
                label = "T",
                initial = vm.loopT,
                range = 0.08f..0.92f,
                confirmLabel = "Definir",
                onConfirm = { value ->
                    vm.updateLoopT(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.SOLIDIFY -> ValueParamDialog(
                title = "Solidificar malha",
                description = "Cria uma casca com espessura nas faces abertas da malha ativa.",
                label = "espessura",
                initial = solidifyValue,
                range = 0.01f..0.5f,
                onConfirm = { value ->
                    solidifyValue = value
                    vm.solidifyMeshOp(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.MERGE -> ValueParamDialog(
                title = "Fundir por distância",
                description = "Une vértices da malha ativa que estejam mais próximos que a tolerância.",
                label = "unid.",
                initial = mergeValue,
                range = 0.001f..0.2f,
                decimals = 3,
                onConfirm = { value ->
                    mergeValue = value
                    vm.mergeByDistance(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.INFLATE -> ValueParamDialog(
                title = "Inflar ou encolher",
                description = "Move a seleção ao longo das normais. Valores negativos encolhem.",
                label = "unid.",
                initial = inflateValue,
                range = -0.5f..0.5f,
                onConfirm = { value ->
                    inflateValue = if (abs(value) < 0.0001f) inflateValue else value
                    vm.inflate(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.RESIZE -> ResizeDialog(
                initial = vm.scene.dims,
                onConfirm = { x, y, z ->
                    vm.setObjectDimensions(x, y, z)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.PROPORTIONAL -> ValueParamDialog(
                title = "Raio proporcional",
                description = "Distância em que a edição proporcional influencia os vértices vizinhos.",
                label = "unid.",
                initial = vm.proportionalRadius,
                range = 0.1f..10f,
                onConfirm = { value ->
                    vm.applyProportionalRadius(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.EXTRUDE_ALONG -> MultiParamDialog(
                title = "Extrudar ao longo",
                description = "Move as faces selecionadas por um vetor em coordenadas globais. Preencha um eixo para extrudar reto ou combine X, Y e Z para uma direção qualquer, como a de outra aresta. O valor Normal empurra cada face na própria normal.",
                params = listOf(
                    DialogParam("Delta X", 0f, -2f..2f),
                    DialogParam("Delta Y", 0.25f, -2f..2f),
                    DialogParam("Delta Z", 0f, -2f..2f),
                    DialogParam("Normal", 0f, -2f..2f)
                ),
                flags = listOf(DialogFlag("Individual", false)),
                onConfirm = { values, _, flags ->
                    vm.extrudeAlong(values[0], values[1], values[2], values[3], flags[0])
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.INSET_DEPTH -> MultiParamDialog(
                title = "Inserir com profundidade",
                description = "Cria um anel interno e move o miolo para dentro ou para fora. A opção Região trabalha apenas na borda externa da seleção.",
                params = listOf(
                    DialogParam("Inserir", 0.15f, 0.01f..0.45f),
                    DialogParam("Profundidade", 0.1f, -1f..1f)
                ),
                flags = listOf(DialogFlag("Região", false)),
                onConfirm = { values, _, flags ->
                    vm.insetDepth(values[0], values[1], flags[0])
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.SPIN_EX -> MultiParamDialog(
                title = "Girar perfil (eixo personalizado)",
                description = "Revoluciona as faces selecionadas em torno de um vetor qualquer. Duplicar mantém o perfil original e Fechar extremos une as pontas.",
                params = listOf(
                    DialogParam("Eixo X", 0f, -1f..1f),
                    DialogParam("Eixo Y", 1f, -1f..1f),
                    DialogParam("Eixo Z", 0f, -1f..1f),
                    DialogParam("Ângulo", 180f, -360f..360f, 0),
                    DialogParam("Passos", 12f, 1f..48f, 0)
                ),
                flags = listOf(DialogFlag("Duplicar", false), DialogFlag("Fechar extremos", false)),
                onConfirm = { values, _, flags ->
                    vm.spinEx(
                        values[0], values[1], values[2], values[3],
                        values[4].roundToInt(), flags[0], flags[1]
                    )
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.LOOPCUT_EX -> MultiParamDialog(
                title = "Loop cut na aresta",
                description = "Adiciona vários cortes paralelos a partir da aresta selecionada, com deslize e opção de selecionar o anel.",
                params = listOf(
                    DialogParam("Cortes", 2f, 1f..16f, 0),
                    DialogParam("Deslize", 0f, -0.45f..0.45f)
                ),
                flags = listOf(DialogFlag("Anel", false)),
                onConfirm = { values, _, flags ->
                    vm.loopCutSelectedEx(values[0].roundToInt(), values[1], flags[0])
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.SLIDE -> ValueParamDialog(
                title = "Deslizar",
                description = "Move arestas ou vértices selecionados ao longo das arestas vizinhas.",
                label = "fator",
                initial = 0.3f,
                range = -1f..1f,
                onConfirm = { value ->
                    vm.slideSelection(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.BRIDGE_FACES -> MultiParamDialog(
                title = "Criar ponte entre faces",
                description = "Conecta duas faces selecionadas com segmentos intermediários. Torcer alterna o alinhamento dos vértices.",
                params = listOf(DialogParam("Segmentos", 1f, 1f..16f, 0)),
                flags = listOf(DialogFlag("Torcer", false)),
                onConfirm = { values, _, flags ->
                    vm.bridgeFacesEx(values[0].roundToInt(), flags[0])
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.BRIDGE_LOOPS -> MultiParamDialog(
                title = "Criar ponte entre loops",
                description = "Conecta dois loops de arestas abertos com segmentos intermediários. Torcer alterna o alinhamento dos vértices.",
                params = listOf(DialogParam("Segmentos", 1f, 1f..16f, 0)),
                flags = listOf(DialogFlag("Torcer", false)),
                onConfirm = { values, _, flags ->
                    vm.bridgeLoops(values[0].roundToInt(), flags[0])
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.VERTEX_OP -> MultiParamDialog(
                title = "Transformar vértices",
                description = "Aplica uma operação de vértice à seleção atual, usando o eixo escolhido e um fator.",
                params = listOf(DialogParam("Fator", 0.5f, -2f..2f)),
                choices = listOf(
                    DialogChoice("Operação", VERTEX_OP_NAMES, 0),
                    DialogChoice("Eixo", listOf("X", "Y", "Z"), 1)
                ),
                onConfirm = { values, chosen, _ ->
                    vm.vertexTransform(chosen[0], chosen[1], values[0])
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.RIP -> MultiParamDialog(
                title = "Rasgar",
                description = "Separa a seleção ao longo da aresta ou dos vértices escolhidos e afasta as bordas pelo eixo indicado. Preencher fecha o rasgo com faces.",
                params = listOf(DialogParam("Fator", 0.2f, 0f..1f)),
                choices = listOf(DialogChoice("Direção", listOf("X", "Y", "Z"), 1)),
                flags = listOf(DialogFlag("Preencher", true)),
                onConfirm = { values, chosen, flags ->
                    val dx = if (chosen[0] == 0) 1f else 0f
                    val dy = if (chosen[0] == 1) 1f else 0f
                    val dz = if (chosen[0] == 2) 1f else 0f
                    vm.rip(dx, dy, dz, values[0], flags[0])
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.SELECT_SIMILAR -> {
                val faceMode = vm.scene.mode == MODE_FACE
                val labels = if (faceMode) listOf("Lados", "Normal", "Área") else listOf("Comprimento", "Ângulo entre faces")
                val ids = if (faceMode) listOf(0, 1, 3) else listOf(2, 4)
                MultiParamDialog(
                    title = "Selecionar similares",
                    description = "Usa o primeiro elemento selecionado como referência e marca os demais que combinam com o critério. O limite é o ângulo ou a porcentagem de tolerância.",
                    params = listOf(DialogParam("Limite", 5f, 0f..100f, 1)),
                    choices = listOf(DialogChoice("Critério", labels, 0)),
                    onConfirm = { values, chosen, _ ->
                        vm.selectSimilar(ids.getOrElse(chosen[0]) { 0 }, values[0])
                        opDialog = null
                    },
                    onDismiss = { opDialog = null }
                )
            }
            ValueOp.SELECT_SIDES -> MultiParamDialog(
                title = "Selecionar por lados",
                description = "Marca todas as faces da malha ativa com o número de lados indicado.",
                params = listOf(DialogParam("Lados", 4f, 3f..12f, 0)),
                onConfirm = { values, _, _ ->
                    vm.selectBySides(values[0].roundToInt())
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.REMOVE_DOUBLES -> ValueParamDialog(
                title = "Fundir seleção por distância",
                description = "Une vértices selecionados que estejam mais próximos que a tolerância.",
                label = "unid.",
                initial = 0.01f,
                range = 0.0001f..0.1f,
                decimals = 4,
                onConfirm = { value ->
                    vm.removeDoublesSelection(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.REMOVE_DEGENERATE -> ValueParamDialog(
                title = "Remover degenerados",
                description = "Remove faces sem área, com vértices repetidos ou com lados insuficientes.",
                label = "unid.",
                initial = 0.001f,
                range = 0.0001f..0.1f,
                decimals = 4,
                onConfirm = { value ->
                    vm.removeDegenerate(value)
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.BISECT_PLANE -> MultiParamDialog(
                title = "Cortar por plano",
                description = "Corta a malha ativa com um plano em coordenadas de mundo, definido por um ponto e um vetor normal. Escolha o lado mantido e se o corte deve ser preenchido.",
                params = listOf(
                    DialogParam("Ponto X", 0f, -10f..10f),
                    DialogParam("Ponto Y", 0f, -10f..10f),
                    DialogParam("Ponto Z", 0f, -10f..10f),
                    DialogParam("Normal X", 0f, -1f..1f),
                    DialogParam("Normal Y", 1f, -1f..1f),
                    DialogParam("Normal Z", 0f, -1f..1f)
                ),
                choices = listOf(DialogChoice("Manter", listOf("Ambos", "Positivo", "Negativo"), 0)),
                flags = listOf(DialogFlag("Preencher", true)),
                confirmLabel = "Cortar",
                onConfirm = { values, chosen, flags ->
                    vm.bisectPlane(
                        values[0], values[1], values[2], values[3], values[4], values[5],
                        flags[0], chosen[0]
                    )
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.CURSOR_3D -> MultiParamDialog(
                title = "Cursor 3D",
                description = "Define a posição do cursor 3D em coordenadas de mundo. Ele pode ser usado como pivô de transformação e como alvo de snap.",
                params = listOf(
                    DialogParam("X", vm.scene.cursor3D.getOrElse(0) { 0f }, -100f..100f, 3),
                    DialogParam("Y", vm.scene.cursor3D.getOrElse(1) { 0f }, -100f..100f, 3),
                    DialogParam("Z", vm.scene.cursor3D.getOrElse(2) { 0f }, -100f..100f, 3)
                ),
                onConfirm = { values, _, _ ->
                    vm.setCursor3D(values[0], values[1], values[2])
                    opDialog = null
                },
                onDismiss = { opDialog = null }
            )
            ValueOp.KNIFE_PROJECT -> {
                val cutters = vm.scene.objects.withIndex().filter {
                    it.index != vm.scene.active && it.value.visible
                }
                MultiParamDialog(
                    title = "Knife Project",
                    description = if (cutters.isEmpty()) {
                        "Adicione outro objeto visível diferente do ativo para usar como cortador."
                    } else {
                        "Projeta o contorno do objeto escolhido sobre a malha ativa, cortando ao longo das arestas visíveis."
                    },
                    choices = if (cutters.isEmpty()) emptyList() else {
                        listOf(DialogChoice("Objeto cortador", cutters.map { it.value.name }, 0))
                    },
                    confirmLabel = "Projetar",
                    onConfirm = { _, chosen, _ ->
                        if (cutters.isNotEmpty() && chosen.isNotEmpty()) {
                            vm.knifeProject(cutters[chosen[0]].index)
                        }
                        opDialog = null
                    },
                    onDismiss = { opDialog = null }
                )
            }
        }
    }

    if (transformDialog) {
        val kind = (vm.tool - 1).coerceIn(0, 2)
        val axis = vm.axis
        val title = when (kind) {
            0 -> "Mover"
            1 -> "Girar"
            else -> "Escalar"
        } + " · " + AXIS_NAMES[axis]
        val subtitle = when (kind) {
            0 -> if (axis == 0) "Deslocamento no eixo Y" else "Deslocamento em unidades"
            1 -> if (axis == 0) "Ângulo em graus ao redor da câmera" else "Ângulo em graus"
            else -> "Fator de escala (maior que zero)"
        }
        KeypadDialog(
            title = title,
            subtitle = subtitle,
            allowNegative = kind != 2,
            allowDecimal = true,
            range = if (kind == 2) 0.05f..1000f else null,
            onConfirm = { value ->
                vm.applyTransform(kind, axis, value)
                transformDialog = false
            },
            onDismiss = { transformDialog = false }
        )
    }
}

private fun dimensionText(value: Float): String {
    val rounded = (value * 1000f).roundToInt() / 1000f
    if (rounded == 0f) return "0"
    val whole = rounded.roundToInt()
    if (abs(rounded - whole.toFloat()) < 0.0005f) return whole.toString()
    return String.format(java.util.Locale.US, "%.3f", rounded).trimEnd('0').trimEnd('.')
}

@Composable
private fun ResizeDialog(
    initial: FloatArray,
    onConfirm: (Float, Float, Float) -> Unit,
    onDismiss: () -> Unit
) {
    var xText by remember { mutableStateOf(dimensionText(initial.getOrElse(0) { 0f })) }
    var yText by remember { mutableStateOf(dimensionText(initial.getOrElse(1) { 0f })) }
    var zText by remember { mutableStateOf(dimensionText(initial.getOrElse(2) { 0f })) }
    fun parse(text: String): Float = text.trim().replace(',', '.').toFloatOrNull() ?: 0f
    fun filter(text: String): String = text.filter { it.isDigit() || it == '.' || it == ',' }.take(9)
    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier.width(320.dp)
        ) {
            Column {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.InkLift)
                        .padding(horizontal = 12.dp, vertical = 8.dp)
                ) {
                    Text("Redimensionar", style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                }
                HDivider()
                Column(modifier = Modifier.padding(12.dp)) {
                    Text(
                        text = "Define as dimensões da malha ativa em unidades. Use 0 em um eixo para manter o valor atual.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.Muted
                    )
                    Spacer(Modifier.height(10.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        Column(modifier = Modifier.weight(1f)) {
                            Text("X", style = MaterialTheme.typography.labelSmall, color = Kz.Muted, fontSize = 9.5.sp)
                            Spacer(Modifier.height(2.dp))
                            KzTextField(
                                value = xText,
                                onValueChange = { xText = filter(it) },
                                modifier = Modifier.fillMaxWidth(),
                                mono = true
                            )
                        }
                        Column(modifier = Modifier.weight(1f)) {
                            Text("Y", style = MaterialTheme.typography.labelSmall, color = Kz.Muted, fontSize = 9.5.sp)
                            Spacer(Modifier.height(2.dp))
                            KzTextField(
                                value = yText,
                                onValueChange = { yText = filter(it) },
                                modifier = Modifier.fillMaxWidth(),
                                mono = true
                            )
                        }
                        Column(modifier = Modifier.weight(1f)) {
                            Text("Z", style = MaterialTheme.typography.labelSmall, color = Kz.Muted, fontSize = 9.5.sp)
                            Spacer(Modifier.height(2.dp))
                            KzTextField(
                                value = zText,
                                onValueChange = { zText = filter(it) },
                                modifier = Modifier.fillMaxWidth(),
                                mono = true
                            )
                        }
                    }
                    Spacer(Modifier.height(10.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.End
                    ) {
                        FlatButton(text = "Cancelar", onClick = onDismiss)
                        Spacer(Modifier.width(6.dp))
                        FlatButton(
                            text = "Aplicar",
                            onClick = { onConfirm(parse(xText), parse(yText), parse(zText)) },
                            primary = true
                        )
                    }
                }
            }
        }
    }
}

data class DialogParam(
    val label: String,
    val initial: Float,
    val range: ClosedFloatingPointRange<Float>,
    val decimals: Int = 2
)

data class DialogChoice(
    val label: String,
    val options: List<String>,
    val initial: Int = 0
)

data class DialogFlag(
    val label: String,
    val initial: Boolean = false
)

@Composable
private fun MultiParamDialog(
    title: String,
    description: String,
    params: List<DialogParam> = emptyList(),
    choices: List<DialogChoice> = emptyList(),
    flags: List<DialogFlag> = emptyList(),
    confirmLabel: String = "Aplicar",
    onConfirm: (List<Float>, List<Int>, List<Boolean>) -> Unit,
    onDismiss: () -> Unit
) {
    var values by remember {
        mutableStateOf(params.map { it.initial.coerceIn(it.range.start, it.range.endInclusive) })
    }
    var chosen by remember { mutableStateOf(choices.map { it.initial.coerceIn(0, maxOf(0, it.options.size - 1)) }) }
    var toggles by remember { mutableStateOf(flags.map { it.initial }) }
    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier.width(340.dp)
        ) {
            Column {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.InkLift)
                        .padding(horizontal = 12.dp, vertical = 8.dp)
                ) {
                    Text(title, style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                }
                HDivider()
                Column(
                    modifier = Modifier
                        .heightIn(max = 260.dp)
                        .verticalScroll(rememberScrollState())
                        .padding(12.dp)
                ) {
                    Text(description, style = MaterialTheme.typography.bodySmall, color = Kz.Muted)
                    for (ci in choices.indices) {
                        val choice = choices[ci]
                        Spacer(Modifier.height(8.dp))
                        FieldLabel(choice.label)
                        Spacer(Modifier.height(4.dp))
                        val count = choice.options.size
                        if (count <= 3) {
                            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                for (oi in 0 until count) {
                                    FlatButton(
                                        text = choice.options[oi],
                                        onClick = {
                                            chosen = chosen.toMutableList().also { it[ci] = oi }
                                        },
                                        active = chosen.getOrElse(ci) { 0 } == oi,
                                        modifier = Modifier.weight(1f),
                                        height = 24
                                    )
                                }
                            }
                        } else {
                            val rows = (count + 1) / 2
                            for (row in 0 until rows) {
                                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                    for (col in 0..1) {
                                        val oi = row * 2 + col
                                        if (oi < count) {
                                            FlatButton(
                                                text = choice.options[oi],
                                                onClick = {
                                                    chosen = chosen.toMutableList().also { it[ci] = oi }
                                                },
                                                active = chosen.getOrElse(ci) { 0 } == oi,
                                                modifier = Modifier.weight(1f),
                                                height = 24
                                            )
                                        } else {
                                            Spacer(Modifier.weight(1f))
                                        }
                                    }
                                }
                                if (row < rows - 1) Spacer(Modifier.height(4.dp))
                            }
                        }
                    }
                    for (pi in params.indices) {
                        val param = params[pi]
                        Spacer(Modifier.height(6.dp))
                        val current = values.getOrElse(pi) { param.range.start }
                        LabeledSlider(
                            label = param.label,
                            value = current.coerceIn(param.range.start, param.range.endInclusive),
                            valueRange = param.range,
                            display = { formatDecimal(it, param.decimals) },
                            onValueChange = { v ->
                                values = values.toMutableList().also { it[pi] = v }
                            },
                            onCommit = {}
                        )
                    }
                    if (flags.isNotEmpty()) {
                        Spacer(Modifier.height(8.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                            for (fi in flags.indices) {
                                FlatButton(
                                    text = flags[fi].label,
                                    onClick = {
                                        toggles = toggles.toMutableList().also {
                                            it[fi] = !toggles.getOrElse(fi) { false }
                                        }
                                    },
                                    active = toggles.getOrElse(fi) { false },
                                    modifier = Modifier.weight(1f),
                                    height = 24
                                )
                            }
                        }
                    }
                }
                HDivider()
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(10.dp),
                    horizontalArrangement = Arrangement.End
                ) {
                    FlatButton(text = "Cancelar", onClick = onDismiss)
                    Spacer(Modifier.width(6.dp))
                    FlatButton(
                        text = confirmLabel,
                        onClick = { onConfirm(values.toList(), chosen.toList(), toggles.toList()) },
                        primary = true
                    )
                }
            }
        }
    }
}

@Composable
private fun BevelDialog(
    initialWidth: Float,
    initialSegments: Int,
    initialProfile: Float,
    initialPercent: Float,
    initialAngle: Float,
    onConfirm: (Float, Int, Float, Float, Float) -> Unit,
    onDismiss: () -> Unit
) {
    var width by remember { mutableFloatStateOf(initialWidth.coerceIn(0.01f, 0.3f)) }
    var segments by remember { mutableIntStateOf(initialSegments.coerceIn(1, 8)) }
    var profile by remember { mutableFloatStateOf(initialProfile.coerceIn(-1f, 1f)) }
    var percent by remember { mutableFloatStateOf(initialPercent.coerceIn(0f, 50f)) }
    var angle by remember { mutableFloatStateOf(initialAngle.coerceIn(0f, 60f)) }
    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier.width(320.dp)
        ) {
            Column {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.InkLift)
                        .padding(horizontal = 12.dp, vertical = 8.dp)
                ) {
                    Text("Bisel", style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                }
                HDivider()
                Column(modifier = Modifier.padding(12.dp)) {
                    Text(
                        text = "Chanfra as arestas selecionadas no modo Aresta ou a borda das faces selecionadas no modo Face. Sem seleção, chanfra a malha inteira. O perfil controla a curvatura, a porcentagem usa a largura relativa e o ângulo limita quais arestas entram.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.Muted
                    )
                    Spacer(Modifier.height(10.dp))
                    LabeledSlider(
                        label = "Largura",
                        value = width,
                        valueRange = 0.01f..0.3f,
                        display = { formatDecimal(it, 3) },
                        onValueChange = { width = it },
                        onCommit = {}
                    )
                    Spacer(Modifier.height(4.dp))
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        FieldLabel("Segmentos", Modifier.weight(1f))
                        Stepper(
                            valueText = segments.toString(),
                            onMinus = { if (segments > 1) segments-- },
                            onPlus = { if (segments < 8) segments++ },
                            canMinus = segments > 1,
                            canPlus = segments < 8
                        )
                    }
                    Spacer(Modifier.height(4.dp))
                    LabeledSlider(
                        label = "Perfil",
                        value = profile,
                        valueRange = -1f..1f,
                        display = { formatDecimal(it, 2) },
                        onValueChange = { profile = it },
                        onCommit = {}
                    )
                    Spacer(Modifier.height(4.dp))
                    LabeledSlider(
                        label = "Porcento",
                        value = percent,
                        valueRange = 0f..50f,
                        display = { "${it.roundToInt()}%" },
                        onValueChange = { percent = it },
                        onCommit = {}
                    )
                    Spacer(Modifier.height(4.dp))
                    LabeledSlider(
                        label = "Ângulo",
                        value = angle,
                        valueRange = 0f..60f,
                        display = { "${it.roundToInt()}°" },
                        onValueChange = { angle = it },
                        onCommit = {}
                    )
                    Spacer(Modifier.height(10.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.End
                    ) {
                        FlatButton(text = "Cancelar", onClick = onDismiss)
                        Spacer(Modifier.width(6.dp))
                        FlatButton(
                            text = "Aplicar",
                            onClick = { onConfirm(width, segments, profile, percent, angle) },
                            primary = true
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun SpinDialog(
    initialAxis: Int,
    initialAngle: Float,
    initialSteps: Int,
    onConfirm: (Int, Float, Int) -> Unit,
    onDismiss: () -> Unit
) {
    var axis by remember { mutableIntStateOf(initialAxis.coerceIn(0, 2)) }
    var angle by remember { mutableFloatStateOf(initialAngle.coerceIn(-360f, 360f)) }
    var steps by remember { mutableIntStateOf(initialSteps.coerceIn(1, 48)) }
    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier.width(320.dp)
        ) {
            Column {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.InkLift)
                        .padding(horizontal = 12.dp, vertical = 8.dp)
                ) {
                    Text("Girar perfil", style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                }
                HDivider()
                Column(modifier = Modifier.padding(12.dp)) {
                    Text(
                        text = "Revoluciona as faces selecionadas ao redor do eixo escolhido. 360 graus fecha o perfil em um sólido.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.Muted
                    )
                    Spacer(Modifier.height(10.dp))
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        FieldLabel("Eixo", Modifier.weight(1f))
                        val axisNames = listOf("X", "Y", "Z")
                        for (a in 0..2) {
                            FlatButton(
                                text = axisNames[a],
                                onClick = { axis = a },
                                active = axis == a,
                                height = 24,
                                modifier = Modifier.width(36.dp)
                            )
                            if (a < 2) Spacer(Modifier.width(3.dp))
                        }
                    }
                    Spacer(Modifier.height(4.dp))
                    LabeledSlider(
                        label = "Ângulo",
                        value = angle,
                        valueRange = -360f..360f,
                        display = { "${it.roundToInt()}°" },
                        onValueChange = { angle = it },
                        onCommit = {}
                    )
                    Spacer(Modifier.height(4.dp))
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        FieldLabel("Passos", Modifier.weight(1f))
                        Stepper(
                            valueText = steps.toString(),
                            onMinus = { if (steps > 1) steps-- },
                            onPlus = { if (steps < 48) steps++ },
                            canMinus = steps > 1,
                            canPlus = steps < 48
                        )
                    }
                    Spacer(Modifier.height(10.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.End
                    ) {
                        FlatButton(text = "Cancelar", onClick = onDismiss)
                        Spacer(Modifier.width(6.dp))
                        FlatButton(
                            text = "Girar",
                            onClick = { onConfirm(axis, angle, steps) },
                            primary = true
                        )
                    }
                }
            }
        }
    }
}

// ---- Menu bar --------------------------------------------------------------

@Composable
private fun MenuBar(
    vm: EditorViewModel,
    onNewProject: () -> Unit,
    onImport: () -> Unit,
    onAbout: () -> Unit,
    onHelp: () -> Unit,
    onManual: () -> Unit,
    onUpdates: () -> Unit,
    onExportPng: () -> Unit,
    onOpenOp: (ValueOp) -> Unit
) {
    var openMenu by remember { mutableStateOf<String?>(null) }
    fun close() {
        openMenu = null
    }
    val meshMode = vm.scene.mode != MODE_OBJECT
    val selOpLabel = listOf("Substituir", "Somar", "Subtrair")[vm.selectionOp.coerceIn(0, 2)]
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(30.dp)
            .background(Kz.Panel)
            .padding(horizontal = 6.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        BrandMark(modifier = Modifier.size(14.dp))
        Spacer(Modifier.width(5.dp))
        Text(
            text = "Caligo",
            style = MaterialTheme.typography.titleSmall.copy(fontWeight = FontWeight.Bold),
            color = Kz.Paper
        )
        Spacer(Modifier.width(8.dp))

        // Arquivo
        Box {
            MenuTextButton("Arquivo", onClick = { openMenu = "arquivo" }, active = openMenu == "arquivo")
            DropdownMenu(
                expanded = openMenu == "arquivo",
                onDismissRequest = { close() },
                modifier = Modifier.background(Kz.Panel)
            ) {
                MenuAction("Novo projeto", onClick = { close(); onNewProject() })
                MenuAction("Salvar", onClick = { close(); vm.saveProject(false) })
                MenuAction("Salvar como", onClick = { close(); vm.saveProject(true) })
                MenuAction("Importar OBJ, STL, GLB ou GLTF...", onClick = { close(); onImport() })
                MenuAction("Exportar OBJ", onClick = { close(); vm.exportModel(EXPORT_OBJ) })
                MenuAction("Exportar STL", onClick = { close(); vm.exportModel(EXPORT_STL) })
                MenuAction("Exportar GLB", onClick = { close(); vm.exportModel(EXPORT_GLB) })
                MenuAction("Exportar PNG...", onClick = { close(); onExportPng() })
                MenuAction("Sobre o Caligo Modeler", onClick = { close(); onAbout() })
            }
        }

        // Editar
        Box {
            MenuTextButton("Editar", onClick = { openMenu = "editar" }, active = openMenu == "editar")
            DropdownMenu(
                expanded = openMenu == "editar",
                onDismissRequest = { close() },
                modifier = Modifier.background(Kz.Panel)
            ) {
                MenuAction(
                    text = "Desfazer",
                    hint = vm.scene.undoLabel.takeIf { it.isNotEmpty() },
                    enabled = vm.scene.canUndo,
                    onClick = { close(); vm.undo() }
                )
                MenuAction(
                    text = "Refazer",
                    hint = vm.scene.redoLabel.takeIf { it.isNotEmpty() },
                    enabled = vm.scene.canRedo,
                    onClick = { close(); vm.redo() }
                )
                vm.scene.undoStack.take(4).forEachIndexed { depth, label ->
                    if (label.isNotEmpty()) {
                        MenuAction(
                            text = "Voltar: $label",
                            hint = "-${depth + 1}",
                            onClick = { close(); vm.undoSteps(depth + 1) }
                        )
                    }
                }
                vm.scene.redoStack.take(4).forEachIndexed { depth, label ->
                    if (label.isNotEmpty()) {
                        MenuAction(
                            text = "Avançar: $label",
                            hint = "+${depth + 1}",
                            onClick = { close(); vm.redoSteps(depth + 1) }
                        )
                    }
                }
                MenuAction("Duplicar", enabled = vm.scene.selected > 0 || vm.scene.active >= 0, onClick = { close(); vm.duplicateSelection() })
                MenuAction("Apagar", danger = true, enabled = vm.scene.selected > 0 || vm.scene.active >= 0, onClick = { close(); vm.deleteSelection() })
                MenuAction("Selecionar tudo", onClick = { close(); vm.selectAll() })
                MenuAction("Limpar seleção", onClick = { close(); vm.clearSelection() })
                MenuAction("Inverter seleção", onClick = { close(); vm.invertSelection() })
                MenuAction("Modo de seleção: $selOpLabel", enabled = meshMode, onClick = { close(); vm.cycleSelectionOp() })
                MenuAction("Selecionar encadeado", enabled = meshMode, onClick = { close(); vm.selectLinked() })
                MenuAction("Expandir seleção", enabled = meshMode, onClick = { close(); vm.selectMore() })
                MenuAction("Encolher seleção", enabled = meshMode, onClick = { close(); vm.selectLess() })
                MenuAction("Loop de arestas", enabled = vm.scene.mode == MODE_EDGE, onClick = { close(); vm.selectEdgeLoop() })
                MenuAction("Anel de arestas", enabled = vm.scene.mode == MODE_EDGE, onClick = { close(); vm.selectEdgeRing() })
                MenuAction(
                    text = "Selecionar similares...",
                    enabled = meshMode && vm.scene.selected > 0 && vm.scene.mode != MODE_VERTEX,
                    onClick = { close(); onOpenOp(ValueOp.SELECT_SIMILAR) }
                )
                MenuAction("Selecionar contorno", enabled = meshMode, onClick = { close(); vm.selectBoundary() })
                MenuAction("Selecionar não manifold", enabled = meshMode, onClick = { close(); vm.selectNonManifold() })
                MenuAction(
                    text = "Selecionar por lados...",
                    enabled = vm.scene.mode == MODE_FACE,
                    onClick = { close(); onOpenOp(ValueOp.SELECT_SIDES) }
                )
                MenuAction(
                    text = "Caminho mais curto",
                    enabled = meshMode && vm.scene.selected >= 2,
                    onClick = { close(); vm.selectShortestPath() }
                )
            }
        }

        // Visualizar
        Box {
            MenuTextButton("Visualizar", onClick = { openMenu = "visualizar" }, active = openMenu == "visualizar")
            DropdownMenu(
                expanded = openMenu == "visualizar",
                onDismissRequest = { close() },
                modifier = Modifier.background(Kz.Panel)
            ) {
                MenuAction("Perspectiva", hint = if (vm.viewLabel == "Perspectiva") "atual" else null, onClick = { close(); vm.setPreset(0) })
                MenuAction("Topo", hint = if (vm.viewLabel == "Topo") "atual" else null, onClick = { close(); vm.setPreset(1) })
                MenuAction("Frente", hint = if (vm.viewLabel == "Frente") "atual" else null, onClick = { close(); vm.setPreset(2) })
                MenuAction("Costas", hint = if (vm.viewLabel == "Costas") "atual" else null, onClick = { close(); vm.setPreset(4) })
                MenuAction("Lado direito", hint = if (vm.viewLabel == "Lado direito") "atual" else null, onClick = { close(); vm.setPreset(3) })
                MenuAction("Lado esquerdo", hint = if (vm.viewLabel == "Lado esquerdo") "atual" else null, onClick = { close(); vm.setPreset(5) })
                MenuAction("Base", hint = if (vm.viewLabel == "Base") "atual" else null, onClick = { close(); vm.setPreset(6) })
                MenuAction("Ortográfica", onClick = { close(); vm.applyOrtho(true) })
                MenuAction("Perspectiva (lente)", onClick = { close(); vm.applyOrtho(false) })
                MenuAction("Enquadrar tudo", onClick = { close(); vm.frameAll() })
                MenuAction("Enquadrar seleção", onClick = { close(); vm.frameSelection() })
                MenuAction("Usar vista atual como câmera", onClick = { close(); vm.copyViewToSceneCamera() })
                MenuAction("Ir para câmera da cena", onClick = { close(); vm.useSceneCamera() })
            }
        }

        // Adicionar
        Box {
            MenuTextButton("Adicionar", onClick = { openMenu = "adicionar" }, active = openMenu == "adicionar")
            DropdownMenu(
                expanded = openMenu == "adicionar",
                onDismissRequest = { close() },
                modifier = Modifier.background(Kz.Panel)
            ) {
                PRIMITIVE_NAMES.forEachIndexed { type, name ->
                    MenuAction(name, onClick = { close(); vm.addPrimitive(type) })
                }
            }
        }

        // Malha
        Box {
            MenuTextButton("Malha", onClick = { openMenu = "malha" }, active = openMenu == "malha")
            DropdownMenu(
                expanded = openMenu == "malha",
                onDismissRequest = { close() },
                modifier = Modifier.background(Kz.Panel)
            ) {
                MenuAction("Extrudar...", enabled = meshMode && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.EXTRUDE) })
                MenuAction("Extrudar individual...", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.EXTRUDE_INDIVIDUAL) })
                MenuAction("Extrudar ao longo...", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.EXTRUDE_ALONG) })
                MenuAction("Inserir face...", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.INSET) })
                MenuAction("Inserir região...", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.INSET_REGION) })
                MenuAction("Inserir com profundidade...", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.INSET_DEPTH) })
                MenuAction("Bisel...", enabled = (vm.scene.mode == MODE_FACE || vm.scene.mode == MODE_EDGE), onClick = { close(); onOpenOp(ValueOp.BEVEL) })
                MenuAction("Girar perfil...", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.SPIN) })
                MenuAction("Girar perfil (eixo personalizado)...", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.SPIN_EX) })
                MenuAction("Criar face", enabled = (vm.scene.mode == MODE_VERTEX || vm.scene.mode == MODE_EDGE) && vm.scene.selected > 0, onClick = { close(); vm.fillFace() })
                MenuAction("Criar ponte entre faces...", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected == 2, onClick = { close(); onOpenOp(ValueOp.BRIDGE_FACES) })
                MenuAction("Criar ponte entre loops...", enabled = vm.scene.mode == MODE_EDGE && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.BRIDGE_LOOPS) })
                MenuAction("Grid Fill", enabled = vm.scene.mode == MODE_EDGE && vm.scene.selected > 0, onClick = { close(); vm.gridFill() })
                MenuAction("Cortar com linha (arrastar no viewport)", enabled = vm.scene.active >= 0, onClick = { close(); vm.armBisect() })
                MenuAction("Cortar por plano...", enabled = vm.scene.active >= 0, onClick = { close(); onOpenOp(ValueOp.BISECT_PLANE) })
                MenuAction(
                    text = if (vm.knifeArmed) "Faca (ativa): desarmar" else "Faca (cortes interativos)",
                    enabled = meshMode,
                    onClick = { close(); vm.toggleKnife() }
                )
                MenuAction("Knife Project...", enabled = vm.scene.active >= 0 && vm.scene.objects.size > 1, onClick = { close(); onOpenOp(ValueOp.KNIFE_PROJECT) })
                MenuAction("Subdividir", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); vm.subdivide() })
                MenuAction("Loop cut", enabled = meshMode, onClick = { close(); vm.toggleLoop() })
                MenuAction("Loop cut na aresta...", enabled = vm.scene.mode == MODE_EDGE && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.LOOPCUT_EX) })
                MenuAction("Loop na seleção", enabled = vm.scene.mode == MODE_EDGE && vm.scene.selected > 0, onClick = { close(); vm.loopCutSelected() })
                MenuAction("Deslizar aresta ou vértice...", enabled = (vm.scene.mode == MODE_EDGE || vm.scene.mode == MODE_VERTEX) && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.SLIDE) })
                MenuAction("Transformar vértices...", enabled = meshMode && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.VERTEX_OP) })
                MenuAction("Rasgar...", enabled = (vm.scene.mode == MODE_EDGE || vm.scene.mode == MODE_VERTEX) && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.RIP) })
                MenuAction("Dividir seleção", enabled = meshMode && vm.scene.selected > 0, onClick = { close(); vm.splitSelection() })
                MenuAction("Dividir por aresta", enabled = vm.scene.mode == MODE_EDGE && vm.scene.selected > 0, onClick = { close(); vm.splitByEdge() })
                MenuAction("Soldar no centro", enabled = meshMode && vm.scene.selected > 1, onClick = { close(); vm.weldSelection(true) })
                MenuAction("Soldar no primeiro", enabled = meshMode && vm.scene.selected > 1, onClick = { close(); vm.weldSelection(false) })
                MenuAction("Fundir seleção por distância...", enabled = meshMode && vm.scene.selected > 1, onClick = { close(); onOpenOp(ValueOp.REMOVE_DOUBLES) })
                MenuAction("Remover faces degeneradas...", enabled = vm.scene.active >= 0, onClick = { close(); onOpenOp(ValueOp.REMOVE_DEGENERATE) })
                MenuAction("Mesclar", enabled = meshMode && vm.scene.selected > 0, onClick = { close(); vm.mergeSelection() })
                MenuAction("Dissolver", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 1, onClick = { close(); vm.dissolveSelection() })
                MenuAction("Inflar ou encolher...", enabled = meshMode && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.INFLATE) })
                MenuAction("Triangular faces", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); vm.triangulateFaces() })
                MenuAction("Poke faces (leque)", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); vm.pokeFaces() })
                MenuAction("Preencher buracos", enabled = vm.scene.active >= 0, onClick = { close(); vm.fillHoles() })
                MenuAction("Simetrizar em X", enabled = vm.scene.active >= 0, onClick = { close(); vm.symmetrize() })
                MenuAction("Suavizar vértices", enabled = meshMode && vm.scene.selected > 0, onClick = { close(); vm.smoothSelection() })
                MenuAction("Solidificar malha...", enabled = vm.scene.active >= 0, onClick = { close(); onOpenOp(ValueOp.SOLIDIFY) })
                MenuAction("Fundir por distância...", enabled = vm.scene.active >= 0, onClick = { close(); onOpenOp(ValueOp.MERGE) })
                MenuAction("Separar seleção", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); vm.separateSelection() })
                MenuAction("Apagar seleção", danger = true, enabled = meshMode && vm.scene.selected > 0, onClick = { close(); vm.deleteSelection() })
                MenuAction("Inverter normais", enabled = vm.scene.active >= 0, onClick = { close(); vm.flipNormals() })
                MenuAction("Recalcular normais para fora", enabled = vm.scene.active >= 0, onClick = { close(); vm.recalculateNormals() })
            }
        }

        // Objeto
        val hasObject = vm.scene.active >= 0
        Box {
            MenuTextButton("Objeto", onClick = { openMenu = "objeto" }, active = openMenu == "objeto")
            DropdownMenu(
                expanded = openMenu == "objeto",
                onDismissRequest = { close() },
                modifier = Modifier.background(Kz.Panel)
            ) {
                MenuAction("Limpar transformação", enabled = hasObject, onClick = { close(); vm.resetActiveTransform() })
                MenuAction("Aplicar transformação", enabled = hasObject, onClick = { close(); vm.applyObjectTransform() })
                MenuAction("Redimensionar...", enabled = hasObject, onClick = { close(); onOpenOp(ValueOp.RESIZE) })
                MenuAction("Origem no centro da geometria", enabled = hasObject, onClick = { close(); vm.centerOrigin() })
                MenuAction("Apoiar na grade", enabled = hasObject, onClick = { close(); vm.dropToGround() })
                MenuAction("Juntar objetos visíveis", enabled = hasObject && vm.scene.objects.size > 1, onClick = { close(); vm.joinVisibleObjects() })
                MenuAction("Separar partes soltas", enabled = hasObject, onClick = { close(); vm.separateLooseParts() })
                MenuAction("Alternar sombreamento", enabled = hasObject, onClick = { close(); vm.cycleShading() })
                MenuAction("Aplicar modificadores", enabled = hasObject, onClick = { close(); vm.applyModifiers() })
                MenuAction("Converter curva em malha", enabled = hasObject && vm.scene.objects.getOrNull(vm.scene.active)?.isCurve == true, onClick = { close(); vm.convertCurveToMesh() })
                MenuAction("Adicionar osso", enabled = hasObject && vm.scene.objects.getOrNull(vm.scene.active)?.isArmature == true, onClick = { close(); vm.addBone() })
                MenuAction("Vincular à primeira armadura", enabled = hasObject && vm.scene.objects.any { it.isArmature } && vm.scene.objects.getOrNull(vm.scene.active)?.isArmature != true, onClick = { close(); vm.bindActiveToFirstArmature() })
                MenuAction(
                    if (vm.scene.objects.getOrNull(vm.scene.active)?.poseMode == true) "Sair do modo Pose" else "Entrar no modo Pose",
                    enabled = hasObject && vm.scene.objects.getOrNull(vm.scene.active)?.isArmature == true,
                    onClick = { close(); vm.toggleArmaturePose() }
                )
                MenuAction("Adicionar Espelho", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_MIRROR) })
                MenuAction("Adicionar Array", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_ARRAY) })
                MenuAction("Adicionar Subdivisão", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_SUBDIVISION) })
                MenuAction("Adicionar Solidificar", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_SOLIDIFY) })
                MenuAction("Adicionar Triangular", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_TRIANGULATE) })
                MenuAction("Adicionar Bisel", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_BEVEL) })
                MenuAction("Adicionar Booleano", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_BOOLEAN) })
                MenuAction("Adicionar Deformar simples", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_SIMPLE_DEFORM) })
                MenuAction("Adicionar Moldar em forma", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_CAST) })
                MenuAction("Adicionar Deslocar", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_DISPLACE) })
                MenuAction("Adicionar Fundir", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_WELD) })
                MenuAction("Adicionar Suavizar", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_SMOOTH) })
                MenuAction("Adicionar Parafuso", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_SCREW) })
                MenuAction("Adicionar Arame", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_WIREFRAME) })
                MenuAction("Adicionar Decimar", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_DECIMATE) })
                MenuAction("Adicionar Encolher no alvo", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_SHRINKWRAP) })
                MenuAction("Adicionar Gaiola", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_LATTICE) })
                MenuAction("Adicionar Curva", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_CURVE) })
                MenuAction("Adicionar Pele", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_SKIN) })
                MenuAction("Adicionar Multirresolução", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_MULTIRES) })
                MenuAction("Adicionar Remesh", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_REMESH) })
            }
        }

        // Cena
        Box {
            MenuTextButton("Cena", onClick = { openMenu = "cena" }, active = openMenu == "cena")
            DropdownMenu(
                expanded = openMenu == "cena",
                onDismissRequest = { close() },
                modifier = Modifier.background(Kz.Panel)
            ) {
                MenuAction("Adicionar luz de ponto", onClick = { close(); vm.addLight(0) })
                MenuAction("Adicionar luz do sol", onClick = { close(); vm.addLight(1) })
                MenuAction("Adicionar spotlight", onClick = { close(); vm.addLight(2) })
                MenuAction("Adicionar luz de \u00e1rea", onClick = { close(); vm.addLight(3) })
                MenuAction("Restaurar luzes padrão", onClick = { close(); vm.resetLights() })
                MenuAction("Usar vista atual como câmera", onClick = { close(); vm.copyViewToSceneCamera() })
                MenuAction("Ir para câmera da cena", onClick = { close(); vm.useSceneCamera() })
                MenuAction("Exportar PNG...", onClick = { close(); onExportPng() })
            }
        }

        // Ajuda
        Box {
            MenuTextButton("Ajuda", onClick = { openMenu = "ajuda" }, active = openMenu == "ajuda")
            DropdownMenu(
                expanded = openMenu == "ajuda",
                onDismissRequest = { close() },
                modifier = Modifier.background(Kz.Panel)
            ) {
                MenuAction("Manual completo", onClick = { close(); onManual() })
                MenuAction("Guia rápido", onClick = { close(); onHelp() })
                MenuAction("Atualizações...", onClick = { close(); onUpdates() })
                MenuAction("Sobre o Caligo Modeler", onClick = { close(); onAbout() })
            }
        }

        Text(
            text = if (vm.dirty) "${vm.scene.name} \u2022" else vm.scene.name,
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            textAlign = TextAlign.End,
            modifier = Modifier
                .weight(1f)
                .padding(horizontal = 8.dp)
        )
        IconButton(
            kind = KIconKind.Undo,
            onClick = { vm.undo() },
            enabled = vm.scene.canUndo,
            boxSize = 24,
            iconSize = 14,
            tint = Kz.PaperDim,
            label = "Desfazer"
        )
        IconButton(
            kind = KIconKind.Redo,
            onClick = { vm.redo() },
            enabled = vm.scene.canRedo,
            boxSize = 24,
            iconSize = 14,
            tint = Kz.PaperDim,
            label = "Refazer"
        )
    }
}

@Composable
private fun MenuAction(
    text: String,
    hint: String? = null,
    enabled: Boolean = true,
    danger: Boolean = false,
    onClick: () -> Unit
) {
    DropdownMenuItem(
        text = {
            Row(
                modifier = Modifier.width(200.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text(
                    text = text,
                    style = MaterialTheme.typography.bodySmall,
                    color = when {
                        !enabled -> Kz.MutedDark
                        danger -> Kz.Danger
                        else -> Kz.Paper
                    },
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                if (hint != null) {
                    Spacer(Modifier.width(12.dp))
                    Text(
                        text = hint,
                        style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
                        color = if (enabled) Kz.Muted else Kz.MutedDark,
                        maxLines = 1
                    )
                }
            }
        },
        onClick = onClick,
        enabled = enabled,
        modifier = Modifier.height(28.dp),
        contentPadding = PaddingValues(horizontal = 10.dp)
    )
}

@Composable
private fun BrandMark(modifier: Modifier = Modifier) {
    Canvas(modifier = modifier) {
        val stroke = 2.2.dp.toPx()
        val inset = stroke / 2f + 0.5.dp.toPx()
        drawArc(
            color = Kz.Ember,
            startAngle = 48f,
            sweepAngle = 282f,
            useCenter = false,
            topLeft = Offset(inset, inset),
            size = Size(size.width - inset * 2f, size.height - inset * 2f),
            style = Stroke(width = stroke, cap = StrokeCap.Butt)
        )
        drawCircle(
            color = Kz.Gold,
            radius = 1.1.dp.toPx(),
            center = Offset(size.width * 0.82f, size.height * 0.25f)
        )
    }
}

// ---- Tool rail -------------------------------------------------------------

@Composable
private fun ToolRail(vm: EditorViewModel, onOpenOp: (ValueOp) -> Unit) {
    val icons = listOf(KIconKind.Select, KIconKind.Move, KIconKind.Rotate, KIconKind.Scale)
    Column(
        modifier = Modifier
            .width(40.dp)
            .fillMaxHeight()
            .background(Kz.Panel)
            .padding(top = 4.dp, bottom = 4.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(2.dp)
    ) {
        ToolButton(
            kind = KIconKind.Brush,
            label = "Pintura",
            active = vm.paintMode,
            onClick = { vm.togglePaintMode() },
            size = 30
        )
        ToolButton(
            kind = KIconKind.Pencil,
            label = "Esculpir",
            active = vm.sculptMode,
            onClick = { vm.toggleSculptMode() },
            size = 30
        )
        Spacer(Modifier.height(4.dp))
        Box(
            modifier = Modifier
                .width(24.dp)
                .height(1.dp)
                .background(Kz.Border)
        )
        Spacer(Modifier.height(2.dp))
        for (index in 0..3) {
            ToolButton(
                kind = icons[index],
                label = TOOL_NAMES[index],
                active = !vm.sculptMode && !vm.paintMode && vm.tool == index,
                enabled = !vm.sculptMode && !vm.paintMode,
                onClick = { if (!vm.sculptMode && !vm.paintMode) vm.chooseTool(index) },
                size = 30
            )
        }
        Spacer(Modifier.height(4.dp))
        Box(
            modifier = Modifier
                .width(24.dp)
                .height(1.dp)
                .background(Kz.Border)
        )
        Spacer(Modifier.height(2.dp))
        ToolButton(
            kind = KIconKind.Marquee,
            label = "Seleção em caixa",
            active = !vm.sculptMode && !vm.paintMode && vm.marqueeArmed,
            enabled = !vm.sculptMode && !vm.paintMode,
            onClick = { if (!vm.sculptMode && !vm.paintMode) vm.toggleMarquee() },
            size = 30
        )
        ToolButton(
            kind = KIconKind.Loop,
            label = "Loop cut",
            active = !vm.sculptMode && !vm.paintMode && vm.loopArmed,
            enabled = !vm.sculptMode && !vm.paintMode && vm.scene.mode != MODE_OBJECT,
            onClick = { if (!vm.sculptMode && !vm.paintMode) vm.toggleLoop() },
            size = 30
        )
    }
}

// ---- UV editor overlay -----------------------------------------------------

private class UvCanvasView {
    var width = 0f
    var height = 0f
    var zoom by mutableFloatStateOf(1f)
    var panX by mutableFloatStateOf(0f)
    var panY by mutableFloatStateOf(0f)
    var box by mutableStateOf<MarqueeRect?>(null)

    fun side(): Float = minOf(width, height) * 0.86f * zoom
    fun originX(): Float = (width - side()) * 0.5f + panX
    fun originY(): Float = (height - side()) * 0.5f + panY

    fun toScreen(u: Float, v: Float): Offset {
        val s = side()
        return Offset(originX() + u * s, originY() + (1f - v) * s)
    }

    fun toUv(x: Float, y: Float): FloatArray {
        val s = side().coerceAtLeast(1f)
        return floatArrayOf((x - originX()) / s, 1f - (y - originY()) / s)
    }

    fun reset() {
        zoom = 1f
        panX = 0f
        panY = 0f
    }
}

@Composable
private fun UVEditorPanel(vm: EditorViewModel, modifier: Modifier = Modifier) {
    val data = vm.uvEditorData
    val view = remember { UvCanvasView() }
    val island = vm.uvSelectMode == 1
    Column(
        modifier = modifier
            .background(Kz.Panel.copy(alpha = 0.97f), FlatShape)
            .border(1.dp, Kz.Border, FlatShape)
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .height(26.dp)
                .background(Kz.InkLift)
                .padding(start = 8.dp, end = 2.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = "UV 2D",
                style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
                color = Kz.Paper
            )
            Spacer(Modifier.width(4.dp))
            FlatButton(
                text = "Faces",
                onClick = { vm.chooseUvSelectMode(0) },
                active = !island,
                height = 20
            )
            Spacer(Modifier.width(2.dp))
            FlatButton(
                text = "Ilhas",
                onClick = { vm.chooseUvSelectMode(1) },
                active = island,
                height = 20
            )
            Spacer(Modifier.weight(1f))
            IconButton(
                kind = KIconKind.Frame,
                onClick = { view.reset() },
                boxSize = 22,
                iconSize = 12,
                label = "Encaixar UV na vista"
            )
            IconButton(
                kind = KIconKind.Close,
                onClick = { vm.showUvEditor(false) },
                boxSize = 22,
                iconSize = 11,
                label = "Fechar editor de UV"
            )
        }
        HDivider(color = Kz.Border)
        val current = data
        if (current == null || !current.hasUV || current.faceCount == 0) {
            Text(
                text = "A camada ativa não tem UVs. Na aba UV, desdobre ou projete a malha para começar.",
                style = MaterialTheme.typography.bodySmall,
                color = Kz.Muted,
                modifier = Modifier.padding(10.dp)
            )
            return@Column
        }
        Box(
            modifier = Modifier
                .weight(1f)
                .fillMaxWidth()
                .background(Kz.Ink)
        ) {
            Canvas(
                modifier = Modifier
                    .matchParentSize()
                    .pointerInput(vm, island) {
                        uvCanvasGestures(vm, view, island)
                    }
            ) {
                view.width = size.width
                view.height = size.height
                drawUvCanvas(view, current)
            }
            Text(
                text = "${if (island) "Ilhas" else "Faces"} · ${current.selectedFaces}/${current.faceCount} selecionadas · toque para marcar, arraste para caixa, dois dedos movem e aproximam",
                style = MaterialTheme.typography.labelSmall,
                color = Kz.PaperDim,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier
                    .align(Alignment.BottomStart)
                    .padding(4.dp)
                    .background(Kz.Ink.copy(alpha = 0.55f), FlatShape)
                    .padding(horizontal = 4.dp, vertical = 2.dp)
            )
            view.box?.let { rect ->
                MarqueeOverlay(rect = rect, modifier = Modifier.matchParentSize())
            }
        }
    }
}

private fun DrawScope.drawUvCanvas(view: UvCanvasView, data: UvEditorData) {
    val side = view.side()
    val ox = view.originX()
    val oy = view.originY()
    if (side < 2f) return
    val cells = 8
    val cell = side / cells
    for (iy in 0 until cells) {
        for (ix in 0 until cells) {
            val light = (ix + iy) % 2 == 0
            drawRect(
                color = if (light) Kz.InkLift.copy(alpha = 0.55f) else Kz.Panel.copy(alpha = 0.45f),
                topLeft = Offset(ox + ix * cell, oy + iy * cell),
                size = Size(cell, cell)
            )
        }
    }
    for (k in 0..4) {
        val t = k / 4f
        val color = if (k == 2) Kz.BorderStrong.copy(alpha = 0.75f) else Kz.Border.copy(alpha = 0.55f)
        drawLine(color, Offset(ox + t * side, oy), Offset(ox + t * side, oy + side), strokeWidth = 1f)
        drawLine(color, Offset(ox, oy + t * side), Offset(ox + side, oy + t * side), strokeWidth = 1f)
    }
    drawRect(
        color = Kz.BorderStrong,
        topLeft = Offset(ox, oy),
        size = Size(side, side),
        style = Stroke(width = 1.5f)
    )
    fun drawFaces(selectedPass: Boolean) {
        for (f in 0 until data.faceCount) {
            val isSelected = data.selected[f]
            if (isSelected != selectedPass) continue
            val start = data.faceStart[f]
            val len = data.faceLen[f]
            if (start < 0 || len < 3 || start + len > data.cornerCount) continue
            val path = Path()
            for (k in 0 until len) {
                val u = data.uvs[(start + k) * 2]
                val v = data.uvs[(start + k) * 2 + 1]
                val p = view.toScreen(u, v)
                if (k == 0) path.moveTo(p.x, p.y) else path.lineTo(p.x, p.y)
            }
            path.close()
            val overlap = data.overlap[f]
            val stretch = data.stretch[f]
            val fill = when {
                isSelected -> Kz.Ember.copy(alpha = 0.26f)
                overlap -> Kz.Danger.copy(alpha = 0.24f)
                stretch > 0.35f -> Color(0xFFE0A030).copy(alpha = 0.14f)
                else -> Color.Transparent
            }
            if (fill != Color.Transparent) drawPath(path, fill)
            val strokeColor = when {
                isSelected -> Kz.Ember
                overlap -> Kz.Danger
                else -> Kz.PaperDim.copy(alpha = 0.6f)
            }
            drawPath(
                path = path,
                color = strokeColor,
                style = Stroke(
                    width = if (isSelected) 1.7f else 1f,
                    join = StrokeJoin.Miter
                )
            )
        }
    }
    drawFaces(false)
    drawFaces(true)
}

private suspend fun androidx.compose.ui.input.pointer.PointerInputScope.uvCanvasGestures(
    vm: EditorViewModel,
    view: UvCanvasView,
    island: Boolean
) {
    awaitEachGesture {
        val first = awaitFirstDown(requireUnconsumed = false)
        val slop = viewConfiguration.touchSlop
        val downX = first.position.x
        val downY = first.position.y
        var lastX = downX
        var lastY = downY
        var moved = false
        var twoFinger = false
        var boxing = false
        var lastCentroid: Offset? = null
        var lastSpan = 0f
        while (true) {
            val event = awaitPointerEvent()
            if (event.type == PointerEventType.Scroll) continue
            val pressed = event.changes.filter { it.pressed }
            if (pressed.isEmpty()) break
            if (pressed.size >= 2) {
                moved = true
                twoFinger = true
                if (boxing) {
                    boxing = false
                    view.box = null
                }
                var sumX = 0f
                var sumY = 0f
                for (change in pressed) {
                    sumX += change.position.x
                    sumY += change.position.y
                }
                val centroid = Offset(sumX / pressed.size, sumY / pressed.size)
                var spanSum = 0f
                for (change in pressed) {
                    spanSum += hypot(change.position.x - centroid.x, change.position.y - centroid.y)
                }
                val span = spanSum / pressed.size
                val prevCentroid = lastCentroid
                val prevSpan = lastSpan
                lastCentroid = centroid
                lastSpan = span
                if (prevCentroid != null && prevSpan > 1f) {
                    val anchor = view.toUv(centroid.x, centroid.y)
                    view.panX += centroid.x - prevCentroid.x
                    view.panY += centroid.y - prevCentroid.y
                    if (span > 1f) {
                        val factor = (span / prevSpan).coerceIn(0.5f, 2f)
                        view.zoom = (view.zoom * factor).coerceIn(0.25f, 24f)
                    }
                    val side = view.side()
                    view.panX = centroid.x - ((view.width - side) * 0.5f + anchor[0] * side)
                    view.panY = centroid.y - ((view.height - side) * 0.5f + (1f - anchor[1]) * side)
                }
                for (change in pressed) change.consume()
            } else {
                val change = pressed[0]
                val x = change.position.x
                val y = change.position.y
                if (!twoFinger) {
                    if (!moved && hypot(x - downX, y - downY) > slop) {
                        moved = true
                        boxing = true
                    }
                    if (boxing) {
                        view.box = MarqueeRect(downX, downY, x, y)
                    }
                    lastX = x
                    lastY = y
                }
                change.consume()
            }
        }
        if (twoFinger) {
            // The two finger gesture already panned and zoomed.
        } else if (boxing) {
            view.box = null
            val a = view.toUv(downX, downY)
            val b = view.toUv(lastX, lastY)
            vm.uvEditorBoxSelect(a[0], a[1], b[0], b[1], island, vm.selectionOp)
        } else if (!moved) {
            val p = view.toUv(downX, downY)
            vm.uvEditorPick(p[0], p[1], island, vm.selectionOp, 0.02f)
        }
    }
}

// ---- Viewport --------------------------------------------------------------

@OptIn(ExperimentalComposeUiApi::class)
@Composable
private fun Viewport(vm: EditorViewModel, onMarquee: (MarqueeRect?) -> Unit) {
    val packet = vm.framePacket
    val context = androidx.compose.ui.platform.LocalContext.current
    val renderer = remember {
        CaligoRenderer(
            density = context.resources.displayMetrics.density,
            stateProvider = { vm.framePacket },
            onSurfaceResized = { w, h ->
                Handler(Looper.getMainLooper()).post {
                    vm.setViewport(w, h)
                }
            }
        )
    }
    var glView by remember { mutableStateOf<GLSurfaceView?>(null) }
    val lifecycleOwner = LocalLifecycleOwner.current

    DisposableEffect(renderer) {
        vm.attachRenderer(renderer)
        onDispose { vm.detachRenderer(renderer) }
    }

    DisposableEffect(lifecycleOwner) {
        val observer = LifecycleEventObserver { _, event ->
            when (event) {
                Lifecycle.Event.ON_RESUME -> glView?.onResume()
                Lifecycle.Event.ON_PAUSE -> glView?.onPause()
                else -> Unit
            }
        }
        lifecycleOwner.lifecycle.addObserver(observer)
        onDispose {
            lifecycleOwner.lifecycle.removeObserver(observer)
        }
    }

    Box(modifier = Modifier.fillMaxSize()) {
        AndroidView(
            modifier = Modifier.fillMaxSize(),
            factory = { ctx ->
                GLSurfaceView(ctx).apply {
                    setEGLContextClientVersion(3)
                    setEGLConfigChooser(8, 8, 8, 8, 24, 0)
                    setRenderer(renderer)
                    renderer.onRenderRequested = { requestRender() }
                    renderMode = GLSurfaceView.RENDERMODE_WHEN_DIRTY
                    preserveEGLContextOnPause = true
                    glView = this
                    requestRender()
                }
            }
        )
        Box(
            modifier = Modifier
                .matchParentSize()
                .pointerInput(vm) {
                    editorScrollZoom(vm)
                }
                .pointerInput(vm) {
                    editorGestures(vm, onMarquee)
                }
                .pointerInteropFilter { event ->
                    vm.updateStylus(event)
                    false
                }
        )
    }
}

// ---- Viewport header -------------------------------------------------------

@Composable
private fun ViewHeader(
    vm: EditorViewModel,
    onOpenOp: (ValueOp) -> Unit,
    onOpenKeypad: () -> Unit,
    compact: Boolean,
    modifier: Modifier = Modifier
) {
    if (compact) {
        Column(
            modifier = modifier,
            verticalArrangement = Arrangement.spacedBy(4.dp),
            horizontalAlignment = Alignment.Start
        ) {
            ModeDropdown(vm)
            ToolOptions(vm, onOpenOp, onOpenKeypad)
        }
    } else {
        Row(
            modifier = modifier,
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            ModeDropdown(vm)
            ToolOptions(vm, onOpenOp, onOpenKeypad)
        }
    }
}

@Composable
private fun ModeDropdown(vm: EditorViewModel) {
    var modeMenu by remember { mutableStateOf(false) }
    Box {
        Row(
            modifier = Modifier
                .height(26.dp)
                .clip(FlatShape)
                .background(Kz.Panel.copy(alpha = 0.92f))
                .border(1.dp, Kz.Border, FlatShape)
                .clickable { modeMenu = true }
                .padding(horizontal = 8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = if (vm.paintMode) {
                    "Pintura"
                } else if (vm.sculptMode) {
                    "Esculpir"
                } else {
                    MODE_NAMES.getOrElse(vm.scene.mode) { "Objeto" }
                },
                style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
                color = Kz.Paper
            )
            Spacer(Modifier.width(6.dp))
            KIcon(kind = KIconKind.Chevron, tint = Kz.Muted, size = 11)
        }
        DropdownMenu(
            expanded = modeMenu,
            onDismissRequest = { modeMenu = false },
            modifier = Modifier.background(Kz.Panel)
        ) {
            for (mode in 0..3) {
                MenuAction(
                    text = MODE_NAMES[mode],
                    hint = if (!vm.sculptMode && !vm.paintMode && mode == vm.scene.mode) "ativo" else null,
                    onClick = {
                        modeMenu = false
                        vm.setMode(mode)
                    }
                )
            }
            val activeObject = vm.scene.objects.getOrNull(vm.scene.active)
            if (activeObject?.isArmature == true) {
                MenuAction(
                    text = "Armadura",
                    hint = if (vm.scene.mode == MODE_ARMATURE) "ativo" else null,
                    onClick = { modeMenu = false; vm.setMode(MODE_ARMATURE) }
                )
                MenuAction(
                    text = "Pose",
                    hint = if (vm.scene.mode == MODE_POSE) "ativo" else null,
                    onClick = { modeMenu = false; vm.setMode(MODE_POSE) }
                )
            }
            MenuAction(
                text = "Esculpir",
                hint = if (vm.sculptMode) "ativo" else null,
                onClick = {
                    modeMenu = false
                    vm.changeSculptMode(true)
                }
            )
            MenuAction(
                text = "Pintura",
                hint = if (vm.paintMode) "ativo" else null,
                onClick = {
                    modeMenu = false
                    vm.changePaintMode(true)
                }
            )
        }
    }
}

@Composable
private fun ToolOptions(
    vm: EditorViewModel,
    onOpenOp: (ValueOp) -> Unit,
    onOpenKeypad: () -> Unit
) {
    Row(
        modifier = Modifier
            .height(26.dp)
            .horizontalScroll(rememberScrollState())
            .clip(FlatShape)
            .background(Kz.Panel.copy(alpha = 0.92f))
            .border(1.dp, Kz.Border, FlatShape)
            .padding(horizontal = 3.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(2.dp)
    ) {
        if (vm.paintMode) {
            HeaderToggle(
                text = if (vm.paintDomain == 0) {
                    PAINT_TOOL_NAMES.getOrElse(vm.paintTool) { "Pincel" }
                } else {
                    "Pincel"
                },
                active = true,
                onClick = {}
            )
            HeaderToggle("Textura", vm.paintDomain == 0, onClick = { vm.choosePaintDomain(0) })
            HeaderToggle("Cantos", vm.paintDomain == 1, onClick = { vm.choosePaintDomain(1) })
            HeaderToggle("Vértices", vm.paintDomain == 2, onClick = { vm.choosePaintDomain(2) })
            if (vm.paintDomain == 0) {
                HeaderToggle("Máscara", vm.paintMask, onClick = { vm.changePaintMask(!vm.paintMask) })
            }
        } else if (vm.sculptMode) {
            HeaderToggle(
                text = SCULPT_BRUSH_NAMES.getOrElse(vm.sculptBrush) { "Pincel" },
                active = true,
                onClick = {}
            )
            HeaderToggle("Adicionar", !vm.sculptSubtract, onClick = { vm.changeSculptSubtract(false) })
            HeaderToggle("Subtrair", vm.sculptSubtract, onClick = { vm.changeSculptSubtract(true) })
            HeaderToggle("X", vm.sculptSymmetryX, onClick = { vm.changeSculptSymmetryX(!vm.sculptSymmetryX) })
            HeaderToggle("Y", vm.sculptSymmetryY, onClick = { vm.changeSculptSymmetryY(!vm.sculptSymmetryY) })
            HeaderToggle("Z", vm.sculptSymmetryZ, onClick = { vm.changeSculptSymmetryZ(!vm.sculptSymmetryZ) })
            HeaderToggle("Remalhar", false, onClick = { vm.remeshSculpt() })
            HeaderToggle("Subdividir", false, onClick = { vm.subdivideSculpt() })
        } else {
            if (vm.scene.mode == MODE_OBJECT) {
                HeaderToggle("Adicionar cubo", false, onClick = { vm.addPrimitive(PRIMITIVE_BOX) })
                HeaderToggle(
                    "Duplicar",
                    false,
                    onClick = { vm.duplicateSelection() }
                )
            } else if (vm.scene.selected > 0) {
                HeaderToggle(
                    "Extrudar",
                    false,
                    onClick = { onOpenOp(ValueOp.EXTRUDE) }
                )
                if (vm.scene.mode == MODE_FACE) {
                    HeaderToggle("Inserir", false, onClick = { onOpenOp(ValueOp.INSET) })
                }
                if (vm.scene.mode == MODE_FACE || vm.scene.mode == MODE_EDGE) {
                    HeaderToggle("Bisel", false, onClick = { onOpenOp(ValueOp.BEVEL) })
                }
            }
            HeaderToggle("Cortar", vm.bisectArmed, onClick = { vm.toggleBisect() })
            if (vm.knifeArmed || vm.scene.knifeActive) {
                if (vm.scene.knifeActive) {
                    HeaderToggle("Concluir", true, onClick = { vm.finishKnife() })
                    HeaderToggle("Cancelar", false, onClick = { vm.cancelKnife() })
                } else {
                    HeaderToggle("Faca", true, onClick = { vm.toggleKnife() })
                }
            } else {
                HeaderToggle("Faca", false, onClick = { vm.toggleKnife() })
            }
            if (vm.tool == TOOL_SELECT) {
                HeaderToggle("Caixa", vm.marqueeArmed, onClick = { vm.toggleMarquee() })
                val selLabel = listOf("Substituir", "Somar", "Subtrair")[vm.selectionOp.coerceIn(0, 2)]
                if (vm.scene.mode != MODE_OBJECT) {
                    HeaderToggle(selLabel, vm.selectionOp != 0, onClick = { vm.cycleSelectionOp() })
                }
                if (vm.scene.mode != MODE_OBJECT) {
                    HeaderToggle("Loop cut", vm.loopArmed, onClick = { vm.toggleLoop() })
                    HeaderToggle(
                        text = "T ${formatDecimal(vm.loopT, 2)}",
                        active = vm.loopArmed || vm.scene.mode == MODE_EDGE,
                        onClick = { onOpenOp(ValueOp.LOOPCUT) }
                    )
                    HeaderToggle("Prop.", vm.proportionalEnabled, onClick = { vm.toggleProportional() })
                    if (vm.proportionalEnabled) {
                        HeaderToggle(
                            text = "R ${formatDecimal(vm.proportionalRadius, 2)}",
                            active = false,
                            onClick = { onOpenOp(ValueOp.PROPORTIONAL) }
                        )
                    }
                }
            } else {
                for (axisIndex in 0..3) {
                    HeaderToggle(
                        text = AXIS_NAMES[axisIndex],
                        active = vm.axis == axisIndex,
                        onClick = { vm.chooseAxis(axisIndex) }
                    )
                }
                HeaderToggle("Valor", false, onClick = onOpenKeypad)
                HeaderToggle("Snap", vm.snapEnabled, onClick = { vm.toggleSnap() })
            }
        }
    }
}

@Composable
private fun HeaderToggle(text: String, active: Boolean, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .height(20.dp)
            .clip(FlatShape)
            .background(if (active) Kz.Blue else Color.Transparent)
            .clickable(onClick = onClick)
            .padding(horizontal = 5.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.labelSmall.copy(
                fontWeight = if (active) FontWeight.SemiBold else FontWeight.Normal
            ),
            color = if (active) Kz.Paper else Kz.PaperDim,
            maxLines = 1
        )
    }
}

// ---- Navigation gizmo ------------------------------------------------------

private data class NavBubble(
    val axis: Int,
    val sign: Int,
    val label: String,
    val x: Float,
    val y: Float,
    val depth: Float
)

private fun navBubbles(view: FloatArray): List<NavBubble> {
    val labels = arrayOf("X", "Y", "Z")
    val list = ArrayList<NavBubble>(6)
    for (axis in 0..2) {
        for (sign in intArrayOf(1, -1)) {
            val wx = if (axis == 0) sign.toFloat() else 0f
            val wy = if (axis == 1) sign.toFloat() else 0f
            val wz = if (axis == 2) sign.toFloat() else 0f
            val cx = view[0] * wx + view[4] * wy + view[8] * wz
            val cy = view[1] * wx + view[5] * wy + view[9] * wz
            val cz = view[2] * wx + view[6] * wy + view[10] * wz
            list.add(NavBubble(axis, sign, labels[axis], cx, cy, cz))
        }
    }
    list.sortBy { it.depth }
    return list
}

@Composable
private fun NavControls(vm: EditorViewModel, modifier: Modifier = Modifier) {
    Column(
        modifier = modifier,
        horizontalAlignment = Alignment.End,
        verticalArrangement = Arrangement.spacedBy(3.dp)
    ) {
        NavigationGizmo(vm = vm, modifier = Modifier.size(96.dp))
        Spacer(Modifier.height(1.dp))
        NavCircleButton(
            kind = KIconKind.ZoomIn,
            label = "Aproximar",
            onClick = { vm.zoom(1.25f) }
        )
        NavCircleButton(
            kind = KIconKind.ZoomOut,
            label = "Afastar",
            onClick = { vm.zoom(0.8f) }
        )
        NavCircleButton(
            kind = KIconKind.Frame,
            label = "Enquadrar tudo",
            onClick = { vm.frameAll() }
        )
        NavCircleButton(
            kind = KIconKind.Target,
            label = "Enquadrar seleção",
            onClick = { vm.frameSelection() }
        )
        NavCircleButton(
            kind = if (vm.ortho) KIconKind.Ortho else KIconKind.Perspective,
            label = if (vm.ortho) {
                "Vista ortográfica, toque para voltar à perspectiva"
            } else {
                "Vista em perspectiva, toque para vista ortográfica"
            },
            active = vm.ortho,
            onClick = { vm.toggleOrtho() }
        )
        Spacer(Modifier.height(2.dp))
        ViewModeSwitch(vm)
    }
}

@Composable
private fun ViewModeSwitch(vm: EditorViewModel) {
    val names = listOf("Sólido", "Material", "Render", "Arame")
    Row(
        modifier = Modifier
            .height(24.dp)
            .clip(FlatShape)
            .background(Kz.Panel.copy(alpha = 0.92f))
            .border(1.dp, Kz.Border, FlatShape)
            .padding(horizontal = 2.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(2.dp)
    ) {
        for (mode in 0..3) {
            HeaderToggle(
                text = names[mode],
                active = vm.viewMode == mode,
                onClick = { vm.chooseViewMode(mode) }
            )
        }
    }
}

@Composable
private fun NavCircleButton(
    kind: KIconKind,
    label: String,
    active: Boolean = false,
    onClick: () -> Unit
) {
    Box(
        modifier = Modifier
            .size(26.dp)
            .clip(CircleShape)
            .background(if (active) Kz.Blue else Kz.Panel.copy(alpha = 0.86f))
            .border(1.dp, if (active) Kz.BlueHigh else Kz.BorderStrong, CircleShape)
            .semantics { contentDescription = label }
            .clickable(onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        KIcon(kind = kind, tint = if (active) Kz.Paper else Kz.PaperDim, size = 14)
    }
}

@Composable
private fun NavigationGizmo(vm: EditorViewModel, modifier: Modifier = Modifier) {
    val packet = vm.framePacket
    val view = packet.view
    val bubbles = remember(view.contentHashCode()) { navBubbles(view) }
    val density = LocalDensity.current
    val radiusPx = with(density) { 33.dp.toPx() }
    val hitRadius = with(density) { 19.dp.toPx() }
    val bubbleSize = 22.dp
    val axisColors = arrayOf(Kz.AxisX, Kz.AxisY, Kz.AxisZ)

    Box(
        modifier = modifier.pointerInput(Unit) {
            val w = size.width.toFloat().coerceAtLeast(1f)
            val h = size.height.toFloat().coerceAtLeast(1f)
            val cx = w * 0.5f
            val cy = h * 0.5f
            awaitEachGesture {
                val down = awaitFirstDown(requireUnconsumed = false)
                fun hitBubble(x: Float, y: Float): NavBubble? {
                    var best: NavBubble? = null
                    var bestDist = hitRadius
                    var bestDepth = -10f
                    for (b in navBubbles(vm.framePacket.view)) {
                        val bx = cx + b.x * radiusPx
                        val by = cy - b.y * radiusPx
                        val d = hypot(x - bx, y - by)
                        val closer = d < bestDist - 2f
                        val tiedNearer = abs(d - bestDist) <= 2f && b.depth > bestDepth
                        if (d < hitRadius && (closer || tiedNearer)) {
                            bestDist = d
                            bestDepth = b.depth
                            best = b
                        }
                    }
                    return best
                }
                val target = hitBubble(down.position.x, down.position.y)
                var dragging = false
                var lastX = down.position.x
                var lastY = down.position.y
                down.consume()
                while (true) {
                    val event = awaitPointerEvent()
                    val change = event.changes.firstOrNull() ?: break
                    if (!change.pressed) break
                    val x = change.position.x
                    val y = change.position.y
                    if (!dragging && hypot(x - down.position.x, y - down.position.y) > viewConfiguration.touchSlop) {
                        dragging = true
                    }
                    if (dragging) {
                        vm.orbit(x - lastX, y - lastY)
                    }
                    lastX = x
                    lastY = y
                    change.consume()
                }
                if (!dragging && target != null) {
                    vm.snapView(target.axis, target.sign)
                }
            }
        },
        contentAlignment = Alignment.Center
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            val c = center
            val current = navBubbles(vm.framePacket.view)
            for (b in current) {
                val color = axisColors[b.axis].copy(alpha = if (b.sign > 0) 0.82f else 0.28f)
                drawLine(
                    color = color,
                    start = c,
                    end = Offset(c.x + b.x * radiusPx, c.y - b.y * radiusPx),
                    strokeWidth = 1.5.dp.toPx(),
                    cap = StrokeCap.Round
                )
            }
            drawCircle(color = Kz.Muted, radius = 2.2.dp.toPx(), center = c)
        }
        for (b in bubbles) {
            val color = axisColors[b.axis]
            val positive = b.sign > 0
            Box(
                modifier = Modifier
                    .offset {
                        IntOffset(
                            (b.x * radiusPx).roundToInt(),
                            (-b.y * radiusPx).roundToInt()
                        )
                    }
                    .size(bubbleSize)
                    .clip(CircleShape)
                    .background(if (positive) color else Color(0xFF262626))
                    .border(
                        width = if (positive) 1.dp else 1.5.dp,
                        color = if (positive) Color(0xFF121212).copy(alpha = 0.45f) else color.copy(alpha = 0.9f),
                        shape = CircleShape
                    ),
                contentAlignment = Alignment.Center
            ) {
                Text(
                    text = b.label,
                    style = TextStyle(
                        fontFamily = Bricolage,
                        fontWeight = FontWeight.Bold,
                        fontSize = 10.sp,
                        color = if (positive) Color(0xFF111111) else color
                    )
                )
            }
        }
    }
}

// ---- Panel handles ---------------------------------------------------------

@Composable
private fun SidebarHandle(
    open: Boolean,
    onToggle: () -> Unit,
    onDragStart: () -> Unit,
    onDrag: (Float) -> Unit,
    onDragEnd: (Float) -> Unit,
    modifier: Modifier = Modifier
) {
    val toggleState = rememberUpdatedState(onToggle)
    val dragStartState = rememberUpdatedState(onDragStart)
    val dragState = rememberUpdatedState(onDrag)
    val dragEndState = rememberUpdatedState(onDragEnd)
    val handleWidth = if (open) 12.dp else 24.dp
    Box(
        modifier = modifier
            .width(handleWidth)
            .background(if (open) Kz.Border else Kz.Panel)
            .pointerInput(Unit) {
                awaitEachGesture {
                    val down = awaitFirstDown(requireUnconsumed = false)
                    val slop = viewConfiguration.touchSlop
                    var totalDx = 0f
                    var dragging = false
                    down.consume()
                    while (true) {
                        val event = awaitPointerEvent()
                        val change = event.changes.firstOrNull() ?: break
                        if (!change.pressed) break
                        totalDx += change.position.x - change.previousPosition.x
                        if (!dragging && abs(totalDx) > slop) {
                            dragging = true
                            dragStartState.value.invoke()
                        }
                        if (dragging) dragState.value.invoke(totalDx)
                        change.consume()
                    }
                    if (dragging) dragEndState.value.invoke(totalDx) else toggleState.value.invoke()
                }
            },
        contentAlignment = Alignment.Center
    ) {
        if (open) {
            Box(
                modifier = Modifier
                    .width(handleWidth - 2.dp)
                    .height(52.dp)
                    .background(Kz.PanelHigh)
                    .border(1.dp, Kz.Border, FlatShape),
                contentAlignment = Alignment.Center
            ) {
                Column(
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(3.dp),
                    modifier = Modifier.padding(vertical = 4.dp)
                ) {
                    KIcon(
                        kind = KIconKind.Chevron,
                        tint = Kz.PaperDim,
                        size = 10,
                        modifier = Modifier.rotate(270f)
                    )
                    for (i in 0..2) {
                        Box(
                            modifier = Modifier
                                .size(2.dp)
                                .background(Kz.BorderStrong)
                        )
                    }
                }
            }
        } else {
            Column(
                modifier = Modifier
                    .fillMaxHeight()
                    .padding(vertical = 6.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.Center
            ) {
                Box(
                    modifier = Modifier
                        .width(handleWidth - 2.dp)
                        .height(30.dp)
                        .background(Kz.PanelHigh)
                        .border(1.dp, Kz.Border, FlatShape),
                    contentAlignment = Alignment.Center
                ) {
                    KIcon(
                        kind = KIconKind.Chevron,
                        tint = Kz.Paper,
                        size = 11,
                        modifier = Modifier.rotate(90f)
                    )
                }
                Spacer(Modifier.height(8.dp))
                Column(
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(1.dp)
                ) {
                    for (ch in "PAINEL") {
                        Text(
                            text = ch.toString(),
                            style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
                            color = Kz.Muted,
                            fontSize = 9.sp
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun SplitHandle(onDrag: (Float) -> Unit, modifier: Modifier = Modifier) {
    val dragState = rememberUpdatedState(onDrag)
    Box(
        modifier = modifier
            .height(8.dp)
            .background(Kz.InkLift)
            .pointerInput(Unit) {
                awaitEachGesture {
                    val down = awaitFirstDown(requireUnconsumed = false)
                    var lastY = down.position.y
                    down.consume()
                    while (true) {
                        val event = awaitPointerEvent()
                        val change = event.changes.firstOrNull() ?: break
                        if (!change.pressed) break
                        val y = change.position.y
                        val dy = y - lastY
                        lastY = y
                        if (dy != 0f) dragState.value.invoke(dy)
                        change.consume()
                    }
                }
            },
        contentAlignment = Alignment.Center
    ) {
        Row(
            horizontalArrangement = Arrangement.spacedBy(3.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            for (i in 0..2) {
                Box(
                    modifier = Modifier
                        .size(2.dp)
                        .background(Kz.BorderStrong)
                )
            }
        }
    }
}

@Composable
private fun ViewHint(text: String, modifier: Modifier = Modifier) {
    Text(
        text = text,
        style = MaterialTheme.typography.labelSmall,
        color = Kz.Ember,
        modifier = modifier
            .background(Kz.Ink.copy(alpha = 0.82f), FlatShape)
            .padding(horizontal = 8.dp, vertical = 4.dp)
    )
}

@Composable
private fun MarqueeOverlay(rect: MarqueeRect, modifier: Modifier = Modifier) {
    Canvas(modifier = modifier) {
        val left = rect.left.coerceIn(0f, size.width)
        val top = rect.top.coerceIn(0f, size.height)
        val right = rect.right.coerceIn(0f, size.width)
        val bottom = rect.bottom.coerceIn(0f, size.height)
        val w = (right - left).coerceAtLeast(0f)
        val h = (bottom - top).coerceAtLeast(0f)
        drawRect(
            color = Kz.Ember.copy(alpha = 0.10f),
            topLeft = Offset(left, top),
            size = Size(w, h)
        )
        drawRect(
            color = Kz.Ember,
            topLeft = Offset(left, top),
            size = Size(w, h),
            style = Stroke(width = 1.dp.toPx())
        )
    }
}

@Composable
private fun CutLineOverlay(line: MarqueeRect, modifier: Modifier = Modifier) {
    Canvas(modifier = modifier) {
        val a = Offset(line.x0.coerceIn(0f, size.width), line.y0.coerceIn(0f, size.height))
        val b = Offset(line.x1.coerceIn(0f, size.width), line.y1.coerceIn(0f, size.height))
        drawLine(color = Kz.Ember.copy(alpha = 0.35f), start = a, end = b, strokeWidth = 4.dp.toPx())
        drawLine(color = Kz.Ember, start = a, end = b, strokeWidth = 1.5.dp.toPx())
        drawCircle(color = Kz.Ember, radius = 3.dp.toPx(), center = a)
        drawCircle(color = Kz.Ember, radius = 3.dp.toPx(), center = b)
    }
}

@Composable
private fun KnifeOverlay(points: FloatArray, modifier: Modifier = Modifier) {
    Canvas(modifier = modifier) {
        val count = points.size / 2
        for (i in 0 until count - 1) {
            val a = Offset(
                points[i * 2].coerceIn(0f, size.width),
                points[i * 2 + 1].coerceIn(0f, size.height)
            )
            val b = Offset(
                points[(i + 1) * 2].coerceIn(0f, size.width),
                points[(i + 1) * 2 + 1].coerceIn(0f, size.height)
            )
            drawLine(color = Kz.Ember.copy(alpha = 0.35f), start = a, end = b, strokeWidth = 4.dp.toPx())
            drawLine(color = Kz.Ember, start = a, end = b, strokeWidth = 1.5.dp.toPx())
        }
        for (i in 0 until count) {
            val p = Offset(
                points[i * 2].coerceIn(0f, size.width),
                points[i * 2 + 1].coerceIn(0f, size.height)
            )
            drawCircle(color = Kz.Paper, radius = 3.5.dp.toPx(), center = p)
            drawCircle(color = Kz.Ember, radius = 2.dp.toPx(), center = p)
        }
    }
}

// ---- Status bar ------------------------------------------------------------

@Composable
private fun AnimationTimeline(vm: EditorViewModel) {
    var expanded by remember { mutableStateOf(true) }
    val armature = vm.scene.objects.getOrNull(vm.scene.active)?.takeIf { it.isArmature }
        ?: vm.scene.objects.firstOrNull { it.isArmature }
    if (armature == null) return

    val start = armature.frameStart.coerceAtMost(armature.frameEnd)
    val end = armature.frameEnd.coerceAtLeast(start + 1)
    val frame = armature.currentFrame.coerceIn(start, end)
    var scrubFrame by remember(vm.scene.active, armature.activeAction) { mutableFloatStateOf(frame.toFloat()) }
    var scrubbing by remember(vm.scene.active, armature.activeAction) { mutableStateOf(false) }
    LaunchedEffect(frame, scrubbing) {
        if (!scrubbing) scrubFrame = frame.toFloat()
    }
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .background(Kz.Panel)
            .padding(horizontal = 10.dp, vertical = 6.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text("ANIMAÇÃO", color = Kz.Muted, fontSize = 10.sp, letterSpacing = 1.sp)
            Spacer(Modifier.weight(1f))
            FlatButton(text = if (expanded) "Ocultar" else "Mostrar", onClick = { expanded = !expanded }, height = 25)
        }
        if (expanded) Row(verticalAlignment = Alignment.CenterVertically) {
            Spacer(Modifier.width(10.dp))
            FlatButton(
                text = if (vm.animationPlaying) "Pausar" else "Play",
                onClick = { vm.toggleAnimationPlayback() },
                enabled = armature.activeAction in armature.actions.indices,
                active = vm.animationPlaying,
                height = 25,
                modifier = Modifier.semantics {
                    role = Role.Button
                    contentDescription = if (vm.animationPlaying) "Pausar reprodução" else "Reproduzir ação"
                    stateDescription = if (vm.animationPlaying) "Reproduzindo" else "Em pausa"
                }
            )
            Spacer(Modifier.width(6.dp))
            FlatButton(text = "Parar", onClick = {
                vm.stopAnimationPlayback()
                vm.setCurrentFrame(start)
            }, height = 25)
            Spacer(Modifier.width(12.dp))
            Text(
                "Quadro $frame / $end",
                color = Kz.PaperDim,
                fontSize = 11.sp,
                modifier = Modifier.semantics {
                    contentDescription = "Quadro $frame de $end"
                    liveRegion = LiveRegionMode.Polite
                    stateDescription = "Progresso: $frame de $end"
                    progressBarRangeInfo = ProgressBarRangeInfo(frame.toFloat(), start.toFloat()..end.toFloat())
                }
            )
        }
        if (expanded) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(start.toString(), color = Kz.Muted, fontSize = 10.sp)
                Slider(
                    value = scrubFrame,
                    enabled = armature.activeAction in armature.actions.indices,
                    onValueChange = {
                        scrubbing = true
                        scrubFrame = it
                        vm.stopAnimationPlayback()
                        vm.advanceAnimationFrameAt(it.roundToInt())
                    },
                    onValueChangeFinished = {
                        scrubbing = false
                        vm.stopAnimationPlayback()
                        vm.setCurrentFrame(scrubFrame.roundToInt())
                    },
                    valueRange = start.toFloat()..end.toFloat(),
                    modifier = Modifier.weight(1f).semantics {
                        contentDescription = "Linha do tempo da ação"
                        liveRegion = LiveRegionMode.Polite
                    }
                )
                Text(end.toString(), color = Kz.Muted, fontSize = 10.sp)
            }
        }
    }
}

@Composable
private fun StatusBar(vm: EditorViewModel) {
    val hint = if (vm.isTransforming) {
        "Transformando: arraste e solte para confirmar"
    } else if (vm.tool == TOOL_SELECT) {
        "Toque para selecionar · arraste para orbitar · 2 dedos para deslocar e aproximar"
    } else {
        "Arraste a alça do gizmo para transformar · arraste fora dele para orbitar · 2 dedos para deslocar e aproximar"
    }
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(22.dp)
            .background(Kz.InkLift)
            .padding(horizontal = 8.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(
            text = hint,
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f)
        )
        Spacer(Modifier.width(10.dp))
        Text(
            text = "Caligo Modeler ${BuildConfig.VERSION_NAME}",
            style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
            color = Kz.MutedDark,
            maxLines = 1
        )
    }
}

@Composable
private fun ImportOverlay(text: String) {
    BackHandler(enabled = true) { }
    var phase by remember { mutableFloatStateOf(0f) }
    LaunchedEffect(Unit) {
        val start = withFrameNanos { it }
        while (true) {
            val now = withFrameNanos { it }
            val elapsed = (now - start) / 1_000_000_000f
            phase = (elapsed % 1.15f) / 1.15f
        }
    }
    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Kz.Ink.copy(alpha = 0.88f))
            .pointerInput(Unit) {
                awaitPointerEventScope {
                    while (true) {
                        val event = awaitPointerEvent()
                        event.changes.forEach { it.consume() }
                    }
                }
            },
        contentAlignment = Alignment.Center
    ) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            modifier = Modifier
                .width(280.dp)
                .background(Kz.Panel, FlatShape)
                .border(1.dp, Kz.BorderStrong, FlatShape)
                .padding(horizontal = 18.dp, vertical = 16.dp)
        ) {
            Text(
                text = if (text.startsWith("Exportando")) "EXPORTANDO MODELO" else "IMPORTANDO MODELO",
                style = MaterialTheme.typography.labelSmall.copy(
                    fontFamily = PlexMono,
                    fontWeight = FontWeight.SemiBold
                ),
                color = Kz.Ember,
                letterSpacing = 1.5.sp
            )
            Spacer(modifier = Modifier.height(8.dp))
            Text(
                text = text,
                style = MaterialTheme.typography.bodyMedium,
                color = Kz.Paper,
                textAlign = TextAlign.Center,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis
            )
            Spacer(modifier = Modifier.height(14.dp))
            Canvas(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(3.dp)
            ) {
                drawRect(color = Kz.BorderStrong)
                val segment = size.width * 0.34f
                val x = (size.width - segment) * phase
                drawRect(
                    color = Kz.Ember,
                    topLeft = Offset(x, 0f),
                    size = Size(segment, size.height)
                )
            }
            Spacer(modifier = Modifier.height(9.dp))
            Text(
                text = "Modelos grandes podem levar alguns segundos. O aplicativo continua respondendo.",
                style = MaterialTheme.typography.labelSmall,
                color = Kz.Muted,
                textAlign = TextAlign.Center
            )
        }
    }
}
