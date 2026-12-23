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
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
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

enum class ValueOp { EXTRUDE, INSET, BEVEL, LOOPCUT }

@Composable
fun EditorScreen(vm: EditorViewModel) {
    var marquee by remember { mutableStateOf<MarqueeRect?>(null) }
    var showAbout by remember { mutableStateOf(false) }
    var confirmNew by remember { mutableStateOf(false) }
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
            MenuBar(
                vm = vm,
                onNewProject = { confirmNew = true },
                onImport = { importLauncher.launch(arrayOf("*/*")) },
                onAbout = { showAbout = true },
                onOpenOp = { opDialog = it }
            )
            HDivider()
            Row(modifier = Modifier.weight(1f)) {
                ToolRail(vm = vm, onOpenOp = { opDialog = it })
                Box(
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                        .background(Kz.Viewport)
                ) {
                    Viewport(vm = vm, onMarquee = { marquee = it })

                    ViewHeader(
                        vm = vm,
                        onOpenOp = { opDialog = it },
                        onOpenKeypad = { transformDialog = true },
                        modifier = Modifier
                            .align(Alignment.TopStart)
                            .padding(8.dp)
                    )

                    ViewPresets(
                        vm = vm,
                        modifier = Modifier
                            .align(Alignment.TopEnd)
                            .padding(top = 40.dp, end = 8.dp)
                    )

                    if (vm.loopArmed) {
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
                        MarqueeOverlay(
                            rect = rect,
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

                    val selectionText = if (vm.scene.mode == MODE_OBJECT) {
                        if (vm.scene.active >= 0) "1 objeto ativo" else "Nenhum objeto"
                    } else {
                        "${vm.scene.selected} selecionados"
                    }
                    Text(
                        text = "${MODE_NAMES.getOrElse(vm.scene.mode) { "" }} · $selectionText",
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
                        )
                    }
                }
                VDivider()
                Column(
                    modifier = Modifier
                        .width(250.dp)
                        .fillMaxHeight()
                ) {
                    OutlinerPanel(
                        vm = vm,
                        modifier = Modifier
                            .fillMaxWidth()
                            .weight(0.34f)
                    )
                    HDivider()
                    PropertiesPanel(
                        vm = vm,
                        onImport = { importLauncher.launch(arrayOf("*/*")) },
                        onAbout = { showAbout = true },
                        modifier = Modifier
                            .fillMaxWidth()
                            .weight(0.66f)
                    )
                }
            }
            HDivider()
            StatusBar(vm = vm)
        }
    }

    if (showAbout) {
        AboutDialog(onDismiss = { showAbout = false })
    }
    if (confirmNew) {
        KzAlert(
            title = "Novo projeto",
            text = "O projeto atual será fechado e as alterações não salvas serão perdidas. Continuar?",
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

// ---- Menu bar --------------------------------------------------------------

@Composable
private fun MenuBar(
    vm: EditorViewModel,
    onNewProject: () -> Unit,
    onImport: () -> Unit,
    onAbout: () -> Unit,
    onOpenOp: (ValueOp) -> Unit
) {
    var openMenu by remember { mutableStateOf<String?>(null) }
    fun close() {
        openMenu = null
    }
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
                MenuAction("Importar OBJ/STL...", onClick = { close(); onImport() })
                MenuAction("Exportar OBJ", onClick = { close(); vm.exportModel(EXPORT_OBJ) })
                MenuAction("Exportar STL", onClick = { close(); vm.exportModel(EXPORT_STL) })
                MenuAction("Exportar GLB", onClick = { close(); vm.exportModel(EXPORT_GLB) })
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
                MenuAction("Duplicar", enabled = vm.scene.selected > 0 || vm.scene.active >= 0, onClick = { close(); vm.duplicateSelection() })
                MenuAction("Apagar", danger = true, enabled = vm.scene.selected > 0 || vm.scene.active >= 0, onClick = { close(); vm.deleteSelection() })
                MenuAction("Selecionar tudo", onClick = { close(); vm.selectAll() })
                MenuAction("Limpar seleção", onClick = { close(); vm.clearSelection() })
                MenuAction("Inverter seleção", onClick = { close(); vm.invertSelection() })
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
                MenuAction("Perspectiva", onClick = { close(); vm.setPreset(0) })
                MenuAction("Topo", onClick = { close(); vm.setPreset(1) })
                MenuAction("Frente", onClick = { close(); vm.setPreset(2) })
                MenuAction("Lado", onClick = { close(); vm.setPreset(3) })
                MenuAction("Ortográfica", onClick = { close(); vm.setOrtho(true) })
                MenuAction("Perspectiva (lente)", onClick = { close(); vm.setOrtho(false) })
                MenuAction("Enquadrar tudo", onClick = { close(); vm.frameAll() })
                MenuAction("Enquadrar seleção", onClick = { close(); vm.frameSelection() })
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
        val meshMode = vm.scene.mode != MODE_OBJECT
        Box {
            MenuTextButton("Malha", onClick = { openMenu = "malha" }, active = openMenu == "malha")
            DropdownMenu(
                expanded = openMenu == "malha",
                onDismissRequest = { close() },
                modifier = Modifier.background(Kz.Panel)
            ) {
                MenuAction("Extrudar...", enabled = meshMode && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.EXTRUDE) })
                MenuAction("Inserir face...", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); onOpenOp(ValueOp.INSET) })
                MenuAction("Bisel...", enabled = (vm.scene.mode == MODE_FACE || vm.scene.mode == MODE_EDGE), onClick = { close(); onOpenOp(ValueOp.BEVEL) })
                MenuAction("Subdividir", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 0, onClick = { close(); vm.subdivide() })
                MenuAction("Loop cut", enabled = meshMode, onClick = { close(); vm.toggleLoop() })
                MenuAction("Loop na seleção", enabled = vm.scene.mode == MODE_EDGE && vm.scene.selected > 0, onClick = { close(); vm.loopCutSelected() })
                MenuAction("Mesclar", enabled = meshMode && vm.scene.selected > 0, onClick = { close(); vm.mergeSelection() })
                MenuAction("Dissolver", enabled = vm.scene.mode == MODE_FACE && vm.scene.selected > 1, onClick = { close(); vm.dissolveSelection() })
                MenuAction("Apagar seleção", danger = true, enabled = meshMode && vm.scene.selected > 0, onClick = { close(); vm.deleteSelection() })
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
                MenuAction("Adicionar Espelho", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_MIRROR) })
                MenuAction("Adicionar Array", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_ARRAY) })
                MenuAction("Adicionar Subdivisão", enabled = hasObject, onClick = { close(); vm.addModifier(MODIFIER_SUBDIVISION) })
            }
        }

        Text(
            text = vm.scene.name,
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
        for (index in 0..3) {
            ToolButton(
                kind = icons[index],
                label = TOOL_NAMES[index],
                active = vm.tool == index,
                onClick = { vm.chooseTool(index) },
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
            active = vm.marqueeArmed,
            onClick = { vm.toggleMarquee() },
            size = 30
        )
        ToolButton(
            kind = KIconKind.Loop,
            label = "Loop cut",
            active = vm.loopArmed,
            enabled = vm.scene.mode != MODE_OBJECT,
            onClick = { vm.toggleLoop() },
            size = 30
        )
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

// ---- Viewport header -------------------------------------------------------

@Composable
private fun ViewHeader(
    vm: EditorViewModel,
    onOpenOp: (ValueOp) -> Unit,
    onOpenKeypad: () -> Unit,
    modifier: Modifier = Modifier
) {
    var modeMenu by remember { mutableStateOf(false) }
    Row(
        modifier = modifier,
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp)
    ) {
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
                    text = MODE_NAMES.getOrElse(vm.scene.mode) { "Objeto" },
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
                        hint = if (mode == vm.scene.mode) "ativo" else null,
                        onClick = {
                            modeMenu = false
                            vm.setMode(mode)
                        }
                    )
                }
            }
        }

        Row(
            modifier = Modifier
                .height(26.dp)
                .clip(FlatShape)
                .background(Kz.Panel.copy(alpha = 0.92f))
                .border(1.dp, Kz.Border, FlatShape)
                .padding(horizontal = 3.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(2.dp)
        ) {
            if (vm.tool == TOOL_SELECT) {
                HeaderToggle("Caixa", vm.marqueeArmed, onClick = { vm.toggleMarquee() })
                if (vm.scene.mode != MODE_OBJECT) {
                    HeaderToggle("Loop cut", vm.loopArmed, onClick = { vm.toggleLoop() })
                    HeaderToggle(
                        text = "T ${formatDecimal(vm.loopT, 2)}",
                        active = vm.loopArmed || vm.scene.mode == MODE_EDGE,
                        onClick = { onOpenOp(ValueOp.LOOPCUT) }
                    )
                }
            } else {
                for (axisIndex in 0..3) {
                    HeaderToggle(
                        text = AXIS_NAMES[axisIndex],
                        active = vm.axis == axisIndex,
                        onClick = { vm.chooseAxis(axisIndex) }
                    )
                }
                HeaderToggle("Valor...", false, onClick = onOpenKeypad)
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
            .padding(horizontal = 6.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.labelSmall.copy(fontWeight = if (active) FontWeight.SemiBold else FontWeight.Normal),
            color = if (active) Kz.Paper else Kz.PaperDim,
            maxLines = 1
        )
    }
}

@Composable
private fun ViewPresets(vm: EditorViewModel, modifier: Modifier = Modifier) {
    var preset by remember { mutableIntStateOf(0) }
    var ortho by remember { mutableStateOf(false) }
    Row(
        modifier = modifier
            .height(26.dp)
            .clip(FlatShape)
            .background(Kz.Panel.copy(alpha = 0.92f))
            .border(1.dp, Kz.Border, FlatShape)
            .padding(horizontal = 3.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(2.dp)
    ) {
        val labels = listOf("Persp", "Topo", "Frente", "Lado")
        labels.forEachIndexed { index, label ->
            Box(
                modifier = Modifier
                    .height(20.dp)
                    .clip(FlatShape)
                    .background(if (preset == index) Kz.PanelHigher else Color.Transparent)
                    .clickable {
                        preset = index
                        ortho = index != 0
                        vm.setPreset(index)
                    }
                    .padding(horizontal = 6.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(
                    text = label,
                    style = MaterialTheme.typography.labelSmall,
                    color = if (preset == index) Kz.Paper else Kz.PaperDim,
                    maxLines = 1
                )
            }
        }
        Box(
            modifier = Modifier
                .width(1.dp)
                .height(16.dp)
                .background(Kz.BorderSoft)
        )
        Box(
            modifier = Modifier
                .height(20.dp)
                .clip(FlatShape)
                .background(if (ortho) Kz.Blue else Color.Transparent)
                .clickable {
                    ortho = !ortho
                    vm.setOrtho(ortho)
                }
                .padding(horizontal = 6.dp),
            contentAlignment = Alignment.Center
        ) {
            Text(
                text = "Ort",
                style = MaterialTheme.typography.labelSmall,
                color = if (ortho) Kz.Paper else Kz.PaperDim,
                maxLines = 1
            )
        }
        Box(
            modifier = Modifier
                .size(22.dp)
                .clip(FlatShape)
                .clickable {
                    preset = 0
                    vm.frameAll()
                },
            contentAlignment = Alignment.Center
        ) {
            KIcon(kind = KIconKind.Frame, tint = Kz.PaperDim, size = 13)
        }
        Box(
            modifier = Modifier
                .size(22.dp)
                .clip(FlatShape)
                .clickable { vm.frameSelection() },
            contentAlignment = Alignment.Center
        ) {
            KIcon(kind = KIconKind.Target, tint = Kz.PaperDim, size = 13)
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

// ---- Status bar ------------------------------------------------------------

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
            text = "Caligo Modeler 0.2.0-dev",
            style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
            color = Kz.MutedDark,
            maxLines = 1
        )
    }
}
