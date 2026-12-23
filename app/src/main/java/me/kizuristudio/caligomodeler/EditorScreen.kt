package me.kizuristudio.caligomodeler

import android.opengl.GLSurfaceView
import android.os.Handler
import android.os.Looper
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Text
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import kotlinx.coroutines.delay

enum class SheetTab { SCENE, OBJECT, FILE }
enum class ValueOp { EXTRUDE, INSET, BEVEL, LOOPCUT }

@Composable
fun EditorScreen(vm: EditorViewModel) {
    var sheetTab by remember { mutableStateOf<SheetTab?>(null) }
    var marquee by remember { mutableStateOf<MarqueeRect?>(null) }
    var showOnboarding by remember { mutableStateOf(!vm.onboardingDone()) }
    var showAbout by remember { mutableStateOf(false) }
    var opDialog by remember { mutableStateOf<ValueOp?>(null) }
    var transformDialog by remember { mutableStateOf(false) }
    var extrudeValue by remember { mutableFloatStateOf(0.25f) }
    var insetValue by remember { mutableFloatStateOf(0.12f) }
    var bevelValue by remember { mutableFloatStateOf(0.08f) }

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

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Kz.Ink)
    ) {
        Column(modifier = Modifier.fillMaxSize()) {
            TopBar(vm = vm)
            ThinDivider()
            ModeStrip(vm = vm)

            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .weight(1f)
                    .background(Kz.InkLift)
            ) {
                Viewport(vm = vm, onMarquee = { marquee = it })

                ViewPresetStrip(
                    vm = vm,
                    modifier = Modifier
                        .align(Alignment.TopStart)
                        .padding(10.dp)
                )

                if (vm.loopArmed) {
                    HintPill(
                        text = "Loop cut: toque em uma aresta",
                        modifier = Modifier
                            .align(Alignment.TopCenter)
                            .padding(top = 56.dp)
                    )
                } else if (vm.marqueeArmed && vm.tool == TOOL_SELECT) {
                    HintPill(
                        text = "Caixa: arraste para selecionar",
                        modifier = Modifier
                            .align(Alignment.TopCenter)
                            .padding(top = 56.dp)
                    )
                }

                marquee?.let { rect ->
                    MarqueeOverlay(
                        rect = rect,
                        modifier = Modifier.matchParentSize()
                    )
                }

                StatsPill(
                    text = "${vm.scene.stats.verts} V · ${vm.scene.stats.edges} A · ${vm.scene.stats.faces} F",
                    modifier = Modifier
                        .align(Alignment.BottomStart)
                        .padding(10.dp)
                )
                val selectionText = if (vm.scene.mode == MODE_OBJECT) {
                    if (vm.scene.active >= 0) "1 objeto" else "0 objetos"
                } else {
                    "${vm.scene.selected} selecionados"
                }
                SelectionPill(
                    text = selectionText,
                    modifier = Modifier
                        .align(Alignment.BottomEnd)
                        .padding(10.dp)
                )

                if (showOnboarding) {
                    Box(
                        modifier = Modifier
                            .matchParentSize()
                            .background(Color(0xCC0D0B09))
                            .clickable(onClick = {})
                    )
                    OnboardingCard(
                        onStart = {
                            vm.markOnboardingDone()
                            showOnboarding = false
                        },
                        modifier = Modifier
                            .align(Alignment.Center)
                            .padding(horizontal = 18.dp)
                            .widthIn(max = 420.dp)
                    )
                }
            }

            ThinDivider()
            ToolRow(vm = vm)
            ContextRow(
                vm = vm,
                onOpenOp = { opDialog = it },
                onOpenKeypad = { transformDialog = true }
            )
            ActionRow(
                vm = vm,
                extrudeValue = extrudeValue,
                insetValue = insetValue,
                bevelValue = bevelValue,
                onOpenOp = { opDialog = it }
            )
            ThinDivider()
            BottomBar(
                activeTab = sheetTab,
                onScene = { sheetTab = SheetTab.SCENE },
                onObject = { sheetTab = SheetTab.OBJECT },
                onFile = { sheetTab = SheetTab.FILE }
            )
        }

        vm.snackbar?.let { message ->
            SnackbarPill(
                text = message,
                modifier = Modifier
                    .align(Alignment.BottomCenter)
                    .padding(start = 16.dp, end = 16.dp, bottom = 72.dp)
            )
        }
    }

    if (sheetTab != null) {
        EditorSheet(
            tab = sheetTab ?: SheetTab.SCENE,
            vm = vm,
            onClose = { sheetTab = null },
            onImport = {
                sheetTab = null
                importLauncher.launch(arrayOf("*/*"))
            },
            onAbout = {
                sheetTab = null
                showAbout = true
            }
        )
    }

    if (showAbout) {
        AboutDialog(onDismiss = { showAbout = false })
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
            ValueOp.BEVEL -> ValueParamDialog(
                title = "Bisel",
                description = "Chanfra todas as arestas da malha ativa.",
                label = "largura",
                initial = bevelValue,
                range = 0.01f..0.3f,
                onConfirm = { value ->
                    bevelValue = value
                    vm.bevel(value)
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

@Composable
private fun ThinDivider() {
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(1.dp)
            .background(Kz.Border)
    )
}

// ---- Top bar ---------------------------------------------------------------

@Composable
private fun TopBar(vm: EditorViewModel) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(52.dp)
            .background(Kz.Panel)
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        BrandMark(modifier = Modifier.size(24.dp))
        Spacer(Modifier.width(8.dp))
        Text(
            text = "Caligo",
            style = MaterialTheme.typography.titleLarge,
            color = Kz.Paper
        )
        Spacer(Modifier.width(6.dp))
        Text(
            text = "MODELER",
            style = MaterialTheme.typography.labelSmall.copy(letterSpacing = 1.2.sp),
            color = Kz.Ember
        )
        Text(
            text = vm.scene.name,
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            textAlign = TextAlign.End,
            modifier = Modifier
                .weight(1f)
                .padding(horizontal = 10.dp)
        )
        IconTap(
            kind = KIconKind.Undo,
            onClick = { vm.undo() },
            enabled = vm.scene.canUndo,
            boxSize = 34,
            iconSize = 17,
            background = Kz.Panel,
            tint = Kz.PaperDim
        )
        Spacer(Modifier.width(6.dp))
        IconTap(
            kind = KIconKind.Redo,
            onClick = { vm.redo() },
            enabled = vm.scene.canRedo,
            boxSize = 34,
            iconSize = 17,
            background = Kz.Panel,
            tint = Kz.PaperDim
        )
    }
}

@Composable
private fun BrandMark(modifier: Modifier = Modifier) {
    Canvas(modifier = modifier) {
        val stroke = 3.1.dp.toPx()
        val inset = stroke / 2f + 0.5.dp.toPx()
        drawArc(
            color = Kz.Ember,
            startAngle = 48f,
            sweepAngle = 282f,
            useCenter = false,
            topLeft = Offset(inset, inset),
            size = Size(size.width - inset * 2f, size.height - inset * 2f),
            style = Stroke(width = stroke, cap = StrokeCap.Round)
        )
        drawCircle(
            color = Kz.Gold,
            radius = 1.7.dp.toPx(),
            center = Offset(size.width * 0.82f, size.height * 0.25f)
        )
    }
}

// ---- Mode strip ------------------------------------------------------------

@Composable
private fun ModeStrip(vm: EditorViewModel) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .background(Kz.Ink)
            .padding(horizontal = 10.dp, vertical = 8.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        for (mode in 0..3) {
            val selected = vm.scene.mode == mode
            val shape = RoundedCornerShape(10.dp)
            Box(
                modifier = Modifier
                    .weight(1f)
                    .height(36.dp)
                    .clip(shape)
                    .background(if (selected) Kz.PanelHigher else Kz.Panel)
                    .border(1.dp, if (selected) Kz.Ember else Kz.Border, shape)
                    .clickable { vm.setMode(mode) },
                contentAlignment = Alignment.Center
            ) {
                Text(
                    text = MODE_NAMES[mode],
                    style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
                    color = if (selected) Kz.Paper else Kz.Muted,
                    maxLines = 1
                )
            }
        }
    }
}

// ---- Viewport --------------------------------------------------------------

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
                    editorGestures(vm, onMarquee)
                }
        )
        LaunchedEffect(packet) {
            glView?.requestRender()
        }
    }
}

@Composable
private fun ViewPresetStrip(vm: EditorViewModel, modifier: Modifier = Modifier) {
    var preset by remember { mutableIntStateOf(0) }
    val shape = RoundedCornerShape(12.dp)
    Row(
        modifier = modifier
            .clip(shape)
            .background(Kz.Panel.copy(alpha = 0.88f))
            .border(1.dp, Kz.Border, shape)
            .padding(4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(2.dp)
    ) {
        val labels = listOf("Persp", "Topo", "Frente", "Lado")
        labels.forEachIndexed { index, label ->
            val selected = preset == index
            val itemShape = RoundedCornerShape(8.dp)
            Box(
                modifier = Modifier
                    .clip(itemShape)
                    .background(if (selected) Kz.PanelHigher else Color.Transparent)
                    .border(1.dp, if (selected) Kz.Ember.copy(alpha = 0.7f) else Color.Transparent, itemShape)
                    .clickable {
                        preset = index
                        vm.setPreset(index)
                    }
                    .padding(horizontal = 8.dp, vertical = 7.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(
                    text = label,
                    style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
                    color = if (selected) Kz.Ember else Kz.PaperDim
                )
            }
        }
        Spacer(Modifier.width(2.dp))
        Box(
            modifier = Modifier
                .size(30.dp)
                .clip(RoundedCornerShape(8.dp))
                .clickable {
                    preset = 0
                    vm.frameAll()
                },
            contentAlignment = Alignment.Center
        ) {
            KIcon(kind = KIconKind.Frame, tint = Kz.PaperDim, size = 16)
        }
        Box(
            modifier = Modifier
                .size(30.dp)
                .clip(RoundedCornerShape(8.dp))
                .clickable { vm.frameSelection() },
            contentAlignment = Alignment.Center
        ) {
            KIcon(kind = KIconKind.Target, tint = Kz.PaperDim, size = 16)
        }
    }
}

@Composable
private fun HintPill(text: String, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(50)
    Box(
        modifier = modifier
            .clip(shape)
            .background(Kz.Panel.copy(alpha = 0.92f))
            .border(1.dp, Kz.Ember.copy(alpha = 0.7f), shape)
            .padding(horizontal = 14.dp, vertical = 8.dp)
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.labelMedium,
            color = Kz.Ember
        )
    }
}

@Composable
private fun StatsPill(text: String, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(10.dp)
    Box(
        modifier = modifier
            .clip(shape)
            .background(Kz.Panel.copy(alpha = 0.86f))
            .border(1.dp, Kz.Border, shape)
            .padding(horizontal = 10.dp, vertical = 6.dp)
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.Medium),
            color = Kz.PaperDim
        )
    }
}

@Composable
private fun SelectionPill(text: String, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(10.dp)
    Box(
        modifier = modifier
            .clip(shape)
            .background(Kz.Ember.copy(alpha = 0.16f))
            .border(1.dp, Kz.Ember.copy(alpha = 0.55f), shape)
            .padding(horizontal = 10.dp, vertical = 6.dp)
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
            color = Kz.Ember
        )
    }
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
            color = Kz.Ember.copy(alpha = 0.14f),
            topLeft = Offset(left, top),
            size = Size(w, h)
        )
        drawRect(
            color = Kz.Ember,
            topLeft = Offset(left, top),
            size = Size(w, h),
            style = Stroke(width = 1.5.dp.toPx())
        )
    }
}

@Composable
private fun SnackbarPill(text: String, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(14.dp)
    Box(
        modifier = modifier
            .clip(shape)
            .background(Kz.PanelHigher)
            .border(1.dp, Kz.BorderStrong, shape)
            .padding(horizontal = 16.dp, vertical = 11.dp)
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Paper,
            textAlign = TextAlign.Center,
            maxLines = 2
        )
    }
}

// ---- Tool row --------------------------------------------------------------

@Composable
private fun ToolRow(vm: EditorViewModel) {
    val icons = listOf(KIconKind.Select, KIconKind.Move, KIconKind.Rotate, KIconKind.Scale)
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .background(Kz.Panel)
            .padding(horizontal = 10.dp, vertical = 8.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        for (index in 0..3) {
            val selected = vm.tool == index
            val shape = RoundedCornerShape(12.dp)
            Column(
                modifier = Modifier
                    .weight(1f)
                    .height(54.dp)
                    .clip(shape)
                    .background(if (selected) Kz.Ember.copy(alpha = 0.16f) else Kz.PanelHigh)
                    .border(1.dp, if (selected) Kz.Ember else Kz.Border, shape)
                    .clickable { vm.chooseTool(index) },
                verticalArrangement = Arrangement.Center,
                horizontalAlignment = Alignment.CenterHorizontally
            ) {
                KIcon(
                    kind = icons[index],
                    tint = if (selected) Kz.Ember else Kz.PaperDim,
                    size = 20
                )
                Spacer(Modifier.height(3.dp))
                Text(
                    text = TOOL_NAMES[index],
                    style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
                    color = if (selected) Kz.Ember else Kz.Muted,
                    maxLines = 1
                )
            }
        }
    }
}

// ---- Context row -----------------------------------------------------------

@Composable
private fun ContextRow(
    vm: EditorViewModel,
    onOpenOp: (ValueOp) -> Unit,
    onOpenKeypad: () -> Unit
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .background(Kz.Ink)
            .horizontalScroll(rememberScrollState())
            .padding(horizontal = 10.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        if (vm.tool == TOOL_SELECT) {
            ChipButton(
                text = "Caixa",
                selected = vm.marqueeArmed,
                onClick = { vm.toggleMarquee() },
                leading = {
                    KIcon(
                        kind = KIconKind.Marquee,
                        tint = if (vm.marqueeArmed) Kz.Ember else Kz.PaperDim,
                        size = 13
                    )
                }
            )
            if (vm.scene.mode != MODE_OBJECT) {
                ChipButton(
                    text = "Loop cut",
                    selected = vm.loopArmed,
                    onClick = { vm.toggleLoop() },
                    leading = {
                        KIcon(
                            kind = KIconKind.Loop,
                            tint = if (vm.loopArmed) Kz.Ember else Kz.PaperDim,
                            size = 13
                        )
                    }
                )
                if (vm.loopArmed || vm.scene.mode == MODE_EDGE) {
                    ChipButton(
                        text = "T ${formatDecimal(vm.loopT, 2)}",
                        selected = false,
                        onClick = { onOpenOp(ValueOp.LOOPCUT) }
                    )
                }
            }
            Spacer(Modifier.width(4.dp))
            Text(
                text = when {
                    vm.loopArmed -> "toque em uma aresta"
                    vm.marqueeArmed -> "arraste para marcar"
                    vm.scene.mode == MODE_OBJECT -> "1 dedo orbita · 2 dedos deslocam"
                    else -> "toque para selecionar"
                },
                style = MaterialTheme.typography.labelSmall,
                color = Kz.MutedDark,
                maxLines = 1
            )
        } else {
            for (axisIndex in 0..3) {
                ChipButton(
                    text = AXIS_NAMES[axisIndex],
                    selected = vm.axis == axisIndex,
                    onClick = { vm.chooseAxis(axisIndex) }
                )
            }
            Spacer(Modifier.width(4.dp))
            ChipButton(
                text = "Valor exato",
                selected = false,
                onClick = onOpenKeypad,
                leading = { KIcon(kind = KIconKind.Pencil, tint = Kz.Ember, size = 13) }
            )
        }
    }
}

// ---- Action row ------------------------------------------------------------

@Composable
private fun ActionRow(
    vm: EditorViewModel,
    extrudeValue: Float,
    insetValue: Float,
    bevelValue: Float,
    onOpenOp: (ValueOp) -> Unit
) {
    val mode = vm.scene.mode
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .background(Kz.Panel)
            .horizontalScroll(rememberScrollState())
            .padding(horizontal = 10.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        if (mode == MODE_OBJECT) {
            ChipButton(
                text = "Duplicar",
                selected = false,
                onClick = { vm.duplicateSelection() },
                enabled = vm.scene.active >= 0
            )
            ChipButton(
                text = "Deletar",
                selected = false,
                onClick = { vm.deleteSelection() },
                enabled = vm.scene.active >= 0
            )
            ChipButton(
                text = "Resetar",
                selected = false,
                onClick = { vm.resetActiveTransform() },
                enabled = vm.scene.active >= 0
            )
        } else {
            when (mode) {
                MODE_FACE -> {
                    ChipButton(
                        text = "Extrudar ${formatDecimal(extrudeValue, 2)}",
                        selected = false,
                        onClick = { onOpenOp(ValueOp.EXTRUDE) },
                        enabled = vm.scene.selected > 0
                    )
                    ChipButton(
                        text = "Inserir ${formatDecimal(insetValue, 2)}",
                        selected = false,
                        onClick = { onOpenOp(ValueOp.INSET) },
                        enabled = vm.scene.selected > 0
                    )
                    ChipButton(
                        text = "Bisel ${formatDecimal(bevelValue, 2)}",
                        selected = false,
                        onClick = { onOpenOp(ValueOp.BEVEL) }
                    )
                    ChipButton(
                        text = "Subdividir",
                        selected = false,
                        onClick = { vm.subdivide() },
                        enabled = vm.scene.selected > 0
                    )
                    ChipButton(
                        text = "Duplicar",
                        selected = false,
                        onClick = { vm.duplicateSelection() },
                        enabled = vm.scene.selected > 0
                    )
                    ChipButton(
                        text = "Dissolver",
                        selected = false,
                        onClick = { vm.dissolveSelection() },
                        enabled = vm.scene.selected > 1
                    )
                    ChipButton(
                        text = "Mesclar",
                        selected = false,
                        onClick = { vm.mergeSelection() },
                        enabled = vm.scene.selected > 0
                    )
                }
                MODE_EDGE -> {
                    ChipButton(
                        text = "Extrudar ${formatDecimal(extrudeValue, 2)}",
                        selected = false,
                        onClick = { onOpenOp(ValueOp.EXTRUDE) },
                        enabled = vm.scene.selected > 0
                    )
                    ChipButton(
                        text = "Bisel ${formatDecimal(bevelValue, 2)}",
                        selected = false,
                        onClick = { onOpenOp(ValueOp.BEVEL) }
                    )
                    ChipButton(
                        text = "Loop na seleção",
                        selected = false,
                        onClick = { vm.loopCutSelected() },
                        enabled = vm.scene.selected > 0
                    )
                    ChipButton(
                        text = "Mesclar",
                        selected = false,
                        onClick = { vm.mergeSelection() },
                        enabled = vm.scene.selected > 0
                    )
                }
                MODE_VERTEX -> {
                    ChipButton(
                        text = "Mesclar",
                        selected = false,
                        onClick = { vm.mergeSelection() },
                        enabled = vm.scene.selected > 1
                    )
                }
            }
            ChipButton(
                text = "Deletar",
                selected = false,
                onClick = { vm.deleteSelection() },
                enabled = vm.scene.selected > 0
            )
            Spacer(Modifier.width(2.dp))
            ChipButton(text = "Tudo", selected = false, onClick = { vm.selectAll() })
            ChipButton(text = "Nada", selected = false, onClick = { vm.clearSelection() })
            ChipButton(text = "Inverter", selected = false, onClick = { vm.invertSelection() })
        }
    }
}

// ---- Bottom bar ------------------------------------------------------------

@Composable
private fun BottomBar(
    activeTab: SheetTab?,
    onScene: () -> Unit,
    onObject: () -> Unit,
    onFile: () -> Unit
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .background(Kz.Panel)
            .padding(horizontal = 8.dp, vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        BottomTab(
            icon = KIconKind.Layers,
            label = "Cena",
            active = activeTab == SheetTab.SCENE,
            onClick = onScene,
            modifier = Modifier.weight(1f)
        )
        BottomTab(
            icon = KIconKind.Sliders,
            label = "Objeto",
            active = activeTab == SheetTab.OBJECT,
            onClick = onObject,
            modifier = Modifier.weight(1f)
        )
        BottomTab(
            icon = KIconKind.Folder,
            label = "Arquivo",
            active = activeTab == SheetTab.FILE,
            onClick = onFile,
            modifier = Modifier.weight(1f)
        )
    }
}

@Composable
private fun BottomTab(
    icon: KIconKind,
    label: String,
    active: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier
) {
    Row(
        modifier = modifier
            .clip(RoundedCornerShape(10.dp))
            .clickable(onClick = onClick)
            .padding(vertical = 11.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.Center
    ) {
        KIcon(kind = icon, tint = if (active) Kz.Ember else Kz.PaperDim, size = 18)
        Spacer(Modifier.width(8.dp))
        Text(
            text = label,
            style = MaterialTheme.typography.labelLarge,
            color = if (active) Kz.Ember else Kz.PaperDim
        )
    }
}

// ---- Bottom sheets ---------------------------------------------------------

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun EditorSheet(
    tab: SheetTab,
    vm: EditorViewModel,
    onClose: () -> Unit,
    onImport: () -> Unit,
    onAbout: () -> Unit
) {
    val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
    ModalBottomSheet(
        onDismissRequest = onClose,
        sheetState = sheetState,
        shape = RoundedCornerShape(topStart = 22.dp, topEnd = 22.dp),
        containerColor = Kz.Panel,
        contentColor = Kz.Paper,
        scrimColor = Color(0xB3000000),
        dragHandle = {
            Box(
                modifier = Modifier
                    .padding(top = 10.dp, bottom = 6.dp)
                    .size(width = 38.dp, height = 4.dp)
                    .clip(RoundedCornerShape(50))
                    .background(Kz.BorderStrong)
            )
        }
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .heightIn(max = 620.dp)
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 18.dp)
                .padding(bottom = 18.dp)
                .imePadding()
        ) {
            when (tab) {
                SheetTab.SCENE -> CenaSheetContent(vm = vm, onClose = onClose)
                SheetTab.OBJECT -> ObjetoSheetContent(vm = vm, onClose = onClose)
                SheetTab.FILE -> ArquivoSheetContent(
                    vm = vm,
                    onClose = onClose,
                    onImport = onImport,
                    onAbout = onAbout
                )
            }
        }
    }
}
