package me.kizuristudio.caligomodeler

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.material3.Slider
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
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
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.roundToInt

val OBJECT_PALETTE = listOf(
    "#CCCCCC", "#9A9A9A", "#5C5C5C", "#2E2E2E", "#FF8C1A", "#4772B3",
    "#8CD627", "#45B08C", "#E9C46A", "#E05252", "#9B6BCC", "#EDEDED"
)

enum class PropTab { OBJECT, MODIFIERS, SCENE, UV, PRECISION, FILE }

// ---- Outliner --------------------------------------------------------------

@Composable
fun OutlinerPanel(vm: EditorViewModel, modifier: Modifier = Modifier) {
    var addMenu by remember { mutableStateOf(false) }
    Column(modifier = modifier.background(Kz.Panel)) {
        PanelHeader(title = "Cena") {
            Box {
                IconButton(
                    kind = KIconKind.Plus,
                    onClick = { addMenu = true },
                    boxSize = 22,
                    iconSize = 13,
                    label = "Adicionar primitiva"
                )
                DropdownMenu(
                    expanded = addMenu,
                    onDismissRequest = { addMenu = false },
                    modifier = Modifier.background(Kz.Panel)
                ) {
                    PRIMITIVE_NAMES.forEachIndexed { type, name ->
                        DropdownMenuItem(
                            text = {
                                Text(
                                    text = name,
                                    style = MaterialTheme.typography.bodySmall,
                                    color = Kz.Paper
                                )
                            },
                            onClick = {
                                addMenu = false
                                vm.addPrimitive(type)
                            },
                            modifier = Modifier.height(30.dp)
                        )
                    }
                }
            }
        }
        HDivider(color = Kz.Border)
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .verticalScroll(rememberScrollState())
                .padding(vertical = 2.dp)
        ) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(24.dp)
                    .background(Kz.InkLift)
                    .padding(horizontal = 6.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                KIcon(kind = KIconKind.Chevron, tint = Kz.Muted, size = 12)
                Spacer(Modifier.width(4.dp))
                Text(
                    text = "Coleção",
                    style = MaterialTheme.typography.labelMedium,
                    color = Kz.PaperDim
                )
            }
            if (vm.scene.objects.isEmpty()) {
                Text(
                    text = "Cena vazia. Use o + para adicionar uma primitiva.",
                    style = MaterialTheme.typography.bodySmall,
                    color = Kz.Muted,
                    modifier = Modifier.padding(horizontal = 10.dp, vertical = 8.dp)
                )
            }
            val objects = vm.scene.objects
            var collapsed by remember { mutableStateOf(setOf<Int>()) }
            val childMap = HashMap<Int, ArrayList<Int>>()
            val roots = ArrayList<Int>()
            for (i in objects.indices) {
                val parent = objects[i].parent
                if (parent in objects.indices && parent != i) {
                    childMap.getOrPut(parent) { ArrayList() }.add(i)
                } else {
                    roots.add(i)
                }
            }
            val rows = ArrayList<OutlinerNode>()
            val visited = HashSet<Int>()
            fun walk(index: Int, depth: Int) {
                if (index !in objects.indices || !visited.add(index)) return
                val kids = childMap[index].orEmpty()
                rows.add(OutlinerNode(index, depth, kids.isNotEmpty()))
                if (index !in collapsed) {
                    for (kid in kids) walk(kid, depth + 1)
                }
            }
            for (root in roots) walk(root, 0)
            // Objetos nao visitados so sao raizes se nao tiverem pai valido.
            // Filhos de nos colapsados nao devem aparecer no nivel 0.
            for (i in objects.indices) {
                if (i !in visited) {
                    val parent = objects[i].parent
                    if (parent !in objects.indices || parent == i) {
                        walk(i, 0)
                    }
                }
            }
            rows.forEach { row ->
                val obj = objects[row.index]
                OutlinerRow(
                    vm = vm,
                    index = row.index,
                    obj = obj,
                    depth = row.depth,
                    hasChildren = row.hasChildren,
                    expanded = row.index !in collapsed,
                    onToggle = {
                        collapsed = if (row.index in collapsed) collapsed - row.index else collapsed + row.index
                    }
                )
            }
        }
    }
}

private data class OutlinerNode(val index: Int, val depth: Int, val hasChildren: Boolean)

@Composable
private fun OutlinerRow(
    vm: EditorViewModel,
    index: Int,
    obj: ObjectUi,
    depth: Int,
    hasChildren: Boolean,
    expanded: Boolean,
    onToggle: () -> Unit
) {
    val active = vm.scene.active == index
    val dot = Color(android.graphics.Color.parseColor(obj.colorHex))
    var menu by remember(index) { mutableStateOf(false) }
    Box(modifier = Modifier.fillMaxWidth()) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .height(26.dp)
                .background(if (active) Kz.Blue.copy(alpha = 0.62f) else Color.Transparent)
                .pointerInput(index) {
                    detectTapGestures(
                        onTap = { vm.selectObject(index) },
                        onLongPress = { menu = true }
                    )
                }
                .padding(start = (6 + depth * 12).dp, end = 2.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            if (hasChildren) {
                Box(
                    modifier = Modifier
                        .size(16.dp)
                        .clickable(onClick = onToggle),
                    contentAlignment = Alignment.Center
                ) {
                    KIcon(
                        kind = KIconKind.Chevron,
                        tint = Kz.PaperDim,
                        size = 10,
                        modifier = Modifier.rotate(if (expanded) 0f else -90f)
                    )
                }
            } else {
                Spacer(Modifier.width(16.dp))
            }
            Box(
                modifier = Modifier
                    .size(9.dp)
                    .background(dot)
                    .border(1.dp, Kz.Border, FlatShape)
            )
            Spacer(Modifier.width(6.dp))
            Text(
                text = obj.name,
                style = MaterialTheme.typography.bodySmall.copy(fontWeight = if (active) FontWeight.SemiBold else FontWeight.Normal),
                color = if (obj.visible) Kz.Paper else Kz.MutedDark,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f)
            )
            if (obj.modifiers.isNotEmpty()) {
                Text(
                    text = "${obj.modifiers.size}M",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted,
                    modifier = Modifier.padding(horizontal = 3.dp)
                )
            }
            IconButton(
                kind = if (obj.visible) KIconKind.Eye else KIconKind.EyeOff,
                onClick = { vm.toggleVisibility(index) },
                boxSize = 22,
                iconSize = 13,
                tint = if (obj.visible) Kz.PaperDim else Kz.MutedDark,
                label = "Visibilidade"
            )
            IconButton(
                kind = KIconKind.Copy,
                onClick = { vm.duplicateObject(index) },
                boxSize = 22,
                iconSize = 12,
                tint = Kz.Muted,
                label = "Duplicar objeto"
            )
            IconButton(
                kind = KIconKind.Trash,
                onClick = { vm.deleteObject(index) },
                boxSize = 22,
                iconSize = 12,
                tint = Kz.Muted,
                label = "Apagar objeto"
            )
        }
        DropdownMenu(
            expanded = menu,
            onDismissRequest = { menu = false },
            modifier = Modifier.background(Kz.Panel)
        ) {
            OutlinerMenuItem("Selecionar", onClick = {
                menu = false
                vm.selectObject(index)
            })
            OutlinerMenuItem("Duplicar", onClick = {
                menu = false
                vm.duplicateObject(index)
            })
            OutlinerMenuItem(if (obj.visible) "Ocultar" else "Mostrar", onClick = {
                menu = false
                vm.toggleVisibility(index)
            })
            if (obj.modifiers.isNotEmpty()) {
                OutlinerMenuItem("Aplicar modificadores", onClick = {
                    menu = false
                    vm.selectObject(index)
                    vm.applyModifiers()
                })
            }
            OutlinerMenuItem("Apagar", danger = true, onClick = {
                menu = false
                vm.deleteObject(index)
            })
        }
    }
}

@Composable
private fun OutlinerMenuItem(text: String, danger: Boolean = false, onClick: () -> Unit) {
    DropdownMenuItem(
        text = {
            Text(
                text = text,
                style = MaterialTheme.typography.bodySmall,
                color = if (danger) Kz.Danger else Kz.Paper,
                maxLines = 1
            )
        },
        onClick = onClick,
        modifier = Modifier.height(28.dp)
    )
}

// ---- Properties panel ------------------------------------------------------

@Composable
fun PropertiesPanel(
    vm: EditorViewModel,
    onImport: () -> Unit,
    onAbout: () -> Unit,
    onHelp: () -> Unit,
    onManual: () -> Unit,
    onUpdates: () -> Unit,
    onExportPng: () -> Unit,
    onOpenOp: (ValueOp) -> Unit,
    modifier: Modifier = Modifier
) {
    var tab by remember { mutableStateOf(PropTab.OBJECT) }
    Column(modifier = modifier.background(Kz.Panel)) {
        PanelHeader(
            title = when {
                vm.sculptMode -> "Escultura"
                vm.paintMode -> "Pintura"
                else -> "Propriedades"
            }
        )
        HDivider(color = Kz.Border)
        if (vm.paintMode) {
            Column(
                modifier = Modifier
                    .weight(1f)
                    .verticalScroll(rememberScrollState())
                    .padding(8.dp)
            ) {
                PaintProperties(vm)
            }
        } else if (vm.sculptMode) {
            Column(
                modifier = Modifier
                    .weight(1f)
                    .verticalScroll(rememberScrollState())
                    .padding(8.dp)
            ) {
                SculptProperties(vm)
            }
        } else {
            Row(modifier = Modifier.weight(1f)) {
                Column(
                    modifier = Modifier
                        .width(32.dp)
                        .background(Kz.InkLift)
                        .padding(top = 4.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    PropTabButton(KIconKind.Sliders, "Objeto", tab == PropTab.OBJECT) { tab = PropTab.OBJECT }
                    PropTabButton(KIconKind.Layers, "Modificadores", tab == PropTab.MODIFIERS) { tab = PropTab.MODIFIERS }
                    PropTabButton(KIconKind.Target, "Cena e luzes", tab == PropTab.SCENE) { tab = PropTab.SCENE }
                    PropTabButton(KIconKind.Marquee, "UV", tab == PropTab.UV) { tab = PropTab.UV }
                    PropTabButton(KIconKind.Move, "Precisão, cursor e snap", tab == PropTab.PRECISION) { tab = PropTab.PRECISION }
                    PropTabButton(KIconKind.Folder, "Arquivo", tab == PropTab.FILE) { tab = PropTab.FILE }
                }
                Column(
                    modifier = Modifier
                        .weight(1f)
                        .verticalScroll(rememberScrollState())
                        .padding(8.dp)
                ) {
                    when (tab) {
                        PropTab.OBJECT -> ObjectProperties(vm)
                        PropTab.MODIFIERS -> ModifierProperties(vm)
                        PropTab.SCENE -> SceneProperties(vm)
                        PropTab.UV -> UVProperties(vm)
                        PropTab.PRECISION -> PrecisionProperties(vm, onOpenOp)
                        PropTab.FILE -> FileProperties(vm, onImport, onAbout, onHelp, onManual, onUpdates, onExportPng)
                    }
                }
            }
        }
    }
    if (vm.pendingSculptConfirm != 0) {
        KzAlert(
            title = if (vm.pendingSculptConfirm == 1) "Remalhar por voxels" else "Subdividir malha",
            text = vm.sculptConfirmText,
            confirmLabel = "Continuar",
            onConfirm = { vm.confirmSculptOp() },
            onDismiss = { vm.dismissSculptConfirm() }
        )
    }
}

@Composable
private fun SculptProperties(vm: EditorViewModel) {
    val active = vm.scene.objects.getOrNull(vm.scene.active)
    if (active == null) {
        Text(
            text = "Nenhum objeto pronto para esculpir. Selecione uma malha na cena ou adicione uma primitiva.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(vertical = 6.dp)
        )
        return
    }
    FieldLabel("Pincel")
    Spacer(Modifier.height(4.dp))
    val brushRows = (SCULPT_BRUSH_NAMES.size + 1) / 2
    for (row in 0 until brushRows) {
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            for (col in 0..1) {
                val index = row * 2 + col
                if (index < SCULPT_BRUSH_NAMES.size) {
                    FlatButton(
                        text = SCULPT_BRUSH_NAMES[index],
                        onClick = { vm.chooseSculptBrush(index) },
                        active = vm.sculptBrush == index,
                        modifier = Modifier.weight(1f),
                        height = 24
                    )
                } else {
                    Spacer(Modifier.weight(1f))
                }
            }
        }
        if (row < brushRows - 1) Spacer(Modifier.height(4.dp))
    }
    Spacer(Modifier.height(10.dp))
    var radius by remember(vm.sculptRadiusDp) { mutableFloatStateOf(vm.sculptRadiusDp) }
    LabeledSlider(
        label = "Raio",
        value = radius,
        valueRange = 6f..180f,
        display = { "${it.roundToInt()}" },
        onValueChange = { radius = it },
        onCommit = { vm.changeSculptRadiusDp(radius) }
    )
    var strength by remember(vm.sculptStrength) { mutableFloatStateOf(vm.sculptStrength) }
    LabeledSlider(
        label = "Força",
        value = strength,
        valueRange = 0.02f..1f,
        display = { formatDecimal(it, 2) },
        onValueChange = { strength = it },
        onCommit = { vm.changeSculptStrength(strength) }
    )
    Spacer(Modifier.height(8.dp))
    FieldLabel("Direção")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Adicionar",
            onClick = { vm.changeSculptSubtract(false) },
            active = !vm.sculptSubtract,
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Subtrair",
            onClick = { vm.changeSculptSubtract(true) },
            active = vm.sculptSubtract,
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    Spacer(Modifier.height(8.dp))
    FieldLabel("Simetria")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "X",
            onClick = { vm.changeSculptSymmetryX(!vm.sculptSymmetryX) },
            active = vm.sculptSymmetryX,
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Y",
            onClick = { vm.changeSculptSymmetryY(!vm.sculptSymmetryY) },
            active = vm.sculptSymmetryY,
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Z",
            onClick = { vm.changeSculptSymmetryZ(!vm.sculptSymmetryZ) },
            active = vm.sculptSymmetryZ,
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    Spacer(Modifier.height(10.dp))
    FieldLabel("Máscara")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Inverter",
            onClick = { vm.sculptInvertMask() },
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Limpar",
            onClick = { vm.sculptClearMask() },
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    Spacer(Modifier.height(4.dp))
    Text(
        text = "O pincel Máscara protege a área pintada. Áreas mascaradas recebem menos efeito dos outros pincéis.",
        style = MaterialTheme.typography.labelSmall,
        color = Kz.Muted
    )

    Spacer(Modifier.height(10.dp))
    FieldLabel("Topologia dinâmica")
    Spacer(Modifier.height(4.dp))
    FlatButton(
        text = if (vm.sculptDyntopo) "Topologia dinâmica ativa" else "Topologia dinâmica desligada",
        onClick = { vm.changeSculptDyntopo(!vm.sculptDyntopo) },
        active = vm.sculptDyntopo,
        modifier = Modifier.fillMaxWidth(),
        height = 24
    )
    if (vm.sculptDyntopo) {
        Spacer(Modifier.height(4.dp))
        var detail by remember(vm.sculptDyntopoDetail) { mutableFloatStateOf(vm.sculptDyntopoDetail) }
        LabeledSlider(
            label = "Detalhe",
            value = detail,
            valueRange = 0f..1f,
            display = { formatDecimal(it, 2) },
            onValueChange = { detail = it },
            onCommit = { vm.changeSculptDyntopoDetail(detail) }
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Multirresolução (nível ${vm.multiresLevel} de ${maxOf(0, vm.multiresLevels - 1)})")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Descer",
            onClick = { vm.sculptMultiresStep(-1) },
            enabled = vm.multiresLevel > 0,
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Subir",
            onClick = { vm.sculptMultiresStep(1) },
            enabled = vm.multiresLevel < vm.multiresLevels - 1,
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    Spacer(Modifier.height(4.dp))
    FlatButton(
        text = "Subdividir multirresolução",
        onClick = { vm.sculptMultiresSubdivide() },
        modifier = Modifier.fillMaxWidth(),
        height = 24
    )

    Spacer(Modifier.height(10.dp))
    FieldLabel("Topologia para escultura")
    Spacer(Modifier.height(4.dp))
    FlatButton(
        text = "Remalhar por voxels",
        onClick = { vm.remeshSculpt() },
        primary = true,
        modifier = Modifier.fillMaxWidth(),
        height = 26
    )
    Spacer(Modifier.height(4.dp))
    var resolution by remember(vm.sculptRemeshResolution) { mutableIntStateOf(vm.sculptRemeshResolution) }
    LabeledSlider(
        label = "Resolução",
        value = resolution.toFloat(),
        valueRange = 24f..128f,
        display = { "${it.roundToInt()}" },
        onValueChange = { resolution = it.roundToInt() },
        onCommit = { vm.changeSculptRemeshResolution(resolution) }
    )
    Text(
        text = "A remalhagem por voxels refaz a malha em quads regulares, permitindo esculpir detalhes sem se prender à topologia original. Resoluções maiores geram mais detalhe e levam mais tempo.",
        style = MaterialTheme.typography.labelSmall,
        color = Kz.Muted
    )
    Spacer(Modifier.height(6.dp))
    FlatButton(
        text = "Subdividir malha (Catmull-Clark)",
        onClick = { vm.subdivideSculpt() },
        modifier = Modifier.fillMaxWidth(),
        height = 26
    )
    Spacer(Modifier.height(4.dp))
    Text(
        text = "A subdivisão arredonda e multiplica as faces por quatro, dando mais vértices para esculpir. A escultura age na malha base do objeto; os modificadores continuam visíveis.",
        style = MaterialTheme.typography.labelSmall,
        color = Kz.Muted
    )
    Spacer(Modifier.height(8.dp))
    Text(
        text = "Arraste um dedo sobre a malha para esculpir. Dois dedos giram, movem e aproximam a câmera. Cada pincelada vira um passo no desfazer.",
        style = MaterialTheme.typography.labelSmall,
        color = Kz.PaperDim
    )
}

@Composable
private fun PaintProperties(vm: EditorViewModel) {
    val active = vm.scene.objects.getOrNull(vm.scene.active)
    if (active == null) {
        Text(
            text = "Nenhum objeto com material para pintar. Selecione uma malha na cena ou adicione uma primitiva.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(vertical = 6.dp)
        )
        return
    }
    val mat = active.materials.getOrNull(active.matSlot) ?: active.materials.firstOrNull()
    if (mat == null) {
        Text(
            text = "Nenhum material no objeto ativo.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(vertical = 6.dp)
        )
        return
    }
    var pickerOpen by remember { mutableStateOf(false) }
    var renameIndex by remember { mutableIntStateOf(-1) }
    var renameText by remember { mutableStateOf("") }
    var bakeSize by remember { mutableIntStateOf(512) }

    FieldLabel("Domínio")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        for (domain in 0..2) {
            FlatButton(
                text = PAINT_DOMAIN_NAMES[domain],
                onClick = { vm.choosePaintDomain(domain) },
                active = vm.paintDomain == domain,
                modifier = Modifier.weight(1f),
                height = 24
            )
        }
    }
    Spacer(Modifier.height(8.dp))

    if (vm.paintDomain == 0) {
        FieldLabel("Ferramenta")
        Spacer(Modifier.height(4.dp))
        val toolRows = (PAINT_TOOL_NAMES.size + 1) / 2
        for (row in 0 until toolRows) {
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                for (col in 0..1) {
                    val index = row * 2 + col
                    if (index < PAINT_TOOL_NAMES.size) {
                        FlatButton(
                            text = PAINT_TOOL_NAMES[index],
                            onClick = { vm.choosePaintTool(index) },
                            active = vm.paintTool == index,
                            modifier = Modifier.weight(1f),
                            height = 24
                        )
                    } else {
                        Spacer(Modifier.weight(1f))
                    }
                }
            }
            if (row < toolRows - 1) Spacer(Modifier.height(4.dp))
        }
        Spacer(Modifier.height(8.dp))
    }

    FieldLabel("Cor")
    Spacer(Modifier.height(4.dp))
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        Box(
            modifier = Modifier
                .size(24.dp)
                .clip(FlatShape)
                .background(Color(android.graphics.Color.parseColor(vm.paintColorHex)), FlatShape)
                .border(1.dp, Kz.BorderStrong, FlatShape)
                .clickable { pickerOpen = true }
        )
        Text(
            text = vm.paintColorHex,
            style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
            color = Kz.PaperDim,
            modifier = Modifier.weight(1f)
        )
        FlatButton(
            text = "Escolher",
            onClick = { pickerOpen = true },
            height = 24
        )
    }
    if (pickerOpen) {
        ColorPickerDialog(
            initialHex = vm.paintColorHex,
            recent = vm.recentColors,
            onPreview = { vm.setPaintColor(it) },
            onConfirm = { hex ->
                vm.setPaintColor(hex)
                vm.addRecentColor(hex)
                pickerOpen = false
            },
            onDismiss = { pickerOpen = false }
        )
    }
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        for (hex in DEFAULT_RECENT_COLORS) {
            ColorSwatch(
                hex = hex,
                selected = vm.paintColorHex.equals(hex, true),
                onClick = {
                    vm.setPaintColor(hex)
                    vm.addRecentColor(hex)
                },
                size = 18
            )
        }
    }

    if (vm.paintDomain == 0) {
        Spacer(Modifier.height(8.dp))
        if (vm.paintTool != PAINT_EYEDROPPER && vm.paintTool != PAINT_FILTER) {
            var radius by remember(vm.paintRadiusDp) { mutableFloatStateOf(vm.paintRadiusDp) }
            LabeledSlider(
                label = "Raio",
                value = radius,
                valueRange = 4f..180f,
                display = { "${it.roundToInt()}" },
                onValueChange = { radius = it },
                onCommit = { vm.changePaintRadiusDp(radius) }
            )
        }
        if (vm.paintTool != PAINT_EYEDROPPER) {
            var strength by remember(vm.paintStrength) { mutableFloatStateOf(vm.paintStrength) }
            LabeledSlider(
                label = "Força",
                value = strength,
                valueRange = 0.02f..1f,
                display = { formatDecimal(it, 2) },
                onValueChange = { strength = it },
                onCommit = { vm.changePaintStrength(strength) }
            )
        }
        if (vm.paintTool == PAINT_BRUSH || vm.paintTool == PAINT_ERASER) {
            var hardness by remember(vm.paintHardness) { mutableFloatStateOf(vm.paintHardness) }
            LabeledSlider(
                label = "Dureza",
                value = hardness,
                valueRange = 0f..0.98f,
                display = { formatDecimal(it, 2) },
                onValueChange = { hardness = it },
                onCommit = { vm.changePaintHardness(hardness) }
            )
        }
        if (vm.paintTool != PAINT_EYEDROPPER) {
            Spacer(Modifier.height(4.dp))
            KzCheckbox(
                checked = vm.paintMask,
                onCheckedChange = { vm.changePaintMask(it) },
                label = "Pintar máscara da camada ativa"
            )
        }
        if (vm.paintTool == PAINT_FILTER) {
            Spacer(Modifier.height(4.dp))
            FlatButton(
                text = if (vm.paintMask) "Filtrar máscara" else "Filtrar camada ativa",
                onClick = { vm.paintFilterLayer() },
                primary = true,
                modifier = Modifier.fillMaxWidth(),
                height = 26
            )
        }
        if (vm.paintTool == PAINT_PROJECT) {
            Spacer(Modifier.height(6.dp))
            val rawImages = vm.scene.images.filter { it.mime == "image/x-caligo-rgba" }
            val current = rawImages.firstOrNull { it.index == vm.paintSourceImage } ?: rawImages.firstOrNull()
            FieldLabel("Imagem de origem")
            Spacer(Modifier.height(4.dp))
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                FlatButton(
                    text = "‹",
                    onClick = {
                        if (rawImages.isNotEmpty()) {
                            val idx = rawImages.indexOfFirst { it.index == (current?.index ?: -1) }
                            val next = (idx - 1 + rawImages.size) % rawImages.size
                            vm.choosePaintSourceImage(rawImages[next].index)
                        }
                    },
                    enabled = rawImages.size > 1,
                    modifier = Modifier.width(28.dp),
                    height = 24
                )
                Text(
                    text = current?.name ?: "Nenhuma imagem",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.PaperDim,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                FlatButton(
                    text = "›",
                    onClick = {
                        if (rawImages.isNotEmpty()) {
                            val idx = rawImages.indexOfFirst { it.index == (current?.index ?: -1) }
                            val next = (idx + 1) % rawImages.size
                            vm.choosePaintSourceImage(rawImages[next].index)
                        }
                    },
                    enabled = rawImages.size > 1,
                    modifier = Modifier.width(28.dp),
                    height = 24
                )
            }
            Spacer(Modifier.height(4.dp))
            var projScale by remember(vm.paintProjectScale) { mutableFloatStateOf(vm.paintProjectScale) }
            LabeledSlider(
                label = "Escala",
                value = projScale,
                valueRange = 0.1f..8f,
                display = { formatDecimal(it, 2) },
                onValueChange = { projScale = it },
                onCommit = { vm.changePaintProjectScale(projScale) }
            )
            Text(
                text = "A projeção usa as coordenadas de objeto para amostrar a imagem escolhida.",
                style = MaterialTheme.typography.labelSmall,
                color = Kz.Muted
            )
        }
    } else {
        Spacer(Modifier.height(6.dp))
        Text(
            text = if (vm.paintDomain == 2) {
                "Cada vértice recebe uma cor única compartilhada por todos os cantos."
            } else {
                "Cada canto de face recebe sua própria cor."
            },
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted
        )
        Spacer(Modifier.height(6.dp))
        var radius by remember(vm.paintRadiusDp) { mutableFloatStateOf(vm.paintRadiusDp) }
        LabeledSlider(
            label = "Raio",
            value = radius,
            valueRange = 4f..180f,
            display = { "${it.roundToInt()}" },
            onValueChange = { radius = it },
            onCommit = { vm.changePaintRadiusDp(radius) }
        )
        var strength by remember(vm.paintStrength) { mutableFloatStateOf(vm.paintStrength) }
        LabeledSlider(
            label = "Força",
            value = strength,
            valueRange = 0.02f..1f,
            display = { formatDecimal(it, 2) },
            onValueChange = { strength = it },
            onCommit = { vm.changePaintStrength(strength) }
        )
        var hardness by remember(vm.paintHardness) { mutableFloatStateOf(vm.paintHardness) }
        LabeledSlider(
            label = "Dureza",
            value = hardness,
            valueRange = 0f..0.98f,
            display = { formatDecimal(it, 2) },
            onValueChange = { hardness = it },
            onCommit = { vm.changePaintHardness(hardness) }
        )
        Spacer(Modifier.height(6.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            FlatButton(
                text = "Preencher tudo",
                onClick = { vm.paintFillVertex(false) },
                modifier = Modifier.weight(1f),
                height = 24
            )
            FlatButton(
                text = "Preencher seleção",
                onClick = { vm.paintFillVertex(true) },
                enabled = vm.scene.mode != MODE_OBJECT,
                modifier = Modifier.weight(1f),
                height = 24
            )
        }
    }

    if (vm.paintDomain == 0) {
        Spacer(Modifier.height(10.dp))
        FieldLabel("Camadas de pintura")
        Spacer(Modifier.height(4.dp))
        val layers = mat.paintLayers
        if (layers.isEmpty()) {
            Text(
                text = "Adicione uma camada para pintar sobre o material.",
                style = MaterialTheme.typography.labelSmall,
                color = Kz.Muted
            )
        }
        for (index in layers.indices.reversed()) {
            val layer = layers[index]
            val activeLayer = index == mat.activePaintLayer
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(26.dp)
                    .clip(FlatShape)
                    .background(if (activeLayer) Kz.PanelHigh else Color.Transparent)
                    .clickable { vm.paintSelectLayer(index) }
                    .padding(horizontal = 6.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Box(
                    modifier = Modifier
                        .size(7.dp)
                        .background(if (activeLayer) Kz.Ember else Kz.MutedDark, FlatShape)
                )
                Spacer(Modifier.width(6.dp))
                Text(
                    text = layer.name,
                    style = MaterialTheme.typography.labelMedium,
                    color = if (activeLayer) Kz.Paper else Kz.PaperDim,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                IconButton(
                    kind = if (layer.visible) KIconKind.Eye else KIconKind.EyeOff,
                    onClick = {
                        vm.paintUpdateLayer(
                            index, layer.opacity, layer.blend, !layer.visible,
                            layer.maskInvert, layer.maskStrength
                        )
                    },
                    boxSize = 20,
                    iconSize = 11,
                    label = if (layer.visible) "Ocultar camada" else "Mostrar camada"
                )
            }
        }
        Spacer(Modifier.height(4.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            FlatButton(
                text = "+ Camada",
                onClick = { vm.paintAddLayer() },
                modifier = Modifier.weight(1f),
                height = 24
            )
            FlatButton(
                text = "Renomear",
                onClick = {
                    val index = mat.activePaintLayer
                    if (index >= 0 && index < layers.size) {
                        renameIndex = index
                        renameText = layers[index].name
                    }
                },
                enabled = mat.activePaintLayer in layers.indices,
                modifier = Modifier.weight(1f),
                height = 24
            )
            IconButton(
                kind = KIconKind.Trash,
                onClick = {
                    if (mat.activePaintLayer in layers.indices) vm.paintRemoveLayer(mat.activePaintLayer)
                },
                enabled = mat.activePaintLayer in layers.indices,
                boxSize = 24,
                iconSize = 12,
                label = "Remover camada de pintura"
            )
        }
        val activeIndex = mat.activePaintLayer
        if (activeIndex in layers.indices) {
            val layer = layers[activeIndex]
            Spacer(Modifier.height(6.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                FlatButton(
                    text = "Descer",
                    onClick = { vm.paintMoveLayer(activeIndex, -1) },
                    enabled = activeIndex > 0,
                    modifier = Modifier.weight(1f),
                    height = 22
                )
                FlatButton(
                    text = "Subir",
                    onClick = { vm.paintMoveLayer(activeIndex, 1) },
                    enabled = activeIndex < layers.size - 1,
                    modifier = Modifier.weight(1f),
                    height = 22
                )
                FlatButton(
                    text = "Máscara",
                    onClick = { vm.paintToggleLayerMask(activeIndex, layer.mask < 0) },
                    active = layer.mask >= 0,
                    modifier = Modifier.weight(1f),
                    height = 22
                )
            }
            Spacer(Modifier.height(4.dp))
            var opacity by remember(activeIndex, layer.opacity) { mutableFloatStateOf(layer.opacity) }
            LabeledSlider(
                label = "Opacidade",
                value = opacity,
                valueRange = 0f..1f,
                display = { formatDecimal(it, 2) },
                onValueChange = { opacity = it },
                onCommit = {
                    vm.paintUpdateLayer(
                        activeIndex, opacity, layer.blend, layer.visible,
                        layer.maskInvert, layer.maskStrength
                    )
                }
            )
            Spacer(Modifier.height(4.dp))
            FieldLabel("Mistura")
            Spacer(Modifier.height(3.dp))
            val blendRows = (PAINT_BLEND_NAMES.size + 1) / 2
            for (row in 0 until blendRows) {
                Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                    for (col in 0..1) {
                        val blend = row * 2 + col
                        if (blend < PAINT_BLEND_NAMES.size) {
                            FlatButton(
                                text = PAINT_BLEND_NAMES[blend],
                                onClick = {
                                    vm.paintUpdateLayer(
                                        activeIndex, layer.opacity, blend, layer.visible,
                                        layer.maskInvert, layer.maskStrength
                                    )
                                },
                                active = layer.blend == blend,
                                modifier = Modifier.weight(1f),
                                height = 20
                            )
                        } else {
                            Spacer(Modifier.weight(1f))
                        }
                    }
                }
                if (row < blendRows - 1) Spacer(Modifier.height(3.dp))
            }
            if (layer.mask >= 0) {
                Spacer(Modifier.height(4.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    FlatButton(
                        text = "Inverter máscara",
                        onClick = {
                            vm.paintUpdateLayer(
                                activeIndex, layer.opacity, layer.blend, layer.visible,
                                !layer.maskInvert, layer.maskStrength
                            )
                        },
                        active = layer.maskInvert,
                        modifier = Modifier.weight(1f),
                        height = 22
                    )
                }
                var maskStrength by remember(activeIndex, layer.maskStrength) { mutableFloatStateOf(layer.maskStrength) }
                LabeledSlider(
                    label = "Máscara",
                    value = maskStrength,
                    valueRange = 0f..1f,
                    display = { formatDecimal(it, 2) },
                    onValueChange = { maskStrength = it },
                    onCommit = {
                        vm.paintUpdateLayer(
                            activeIndex, layer.opacity, layer.blend, layer.visible,
                            layer.maskInvert, maskStrength
                        )
                    }
                )
                Text(
                    text = "Ative Pintar máscara para pintar preto ou branco na máscara da camada ativa.",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted
                )
            }
        }
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Bake para textura")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        for (size in listOf(256, 512, 1024, 2048)) {
            FlatButton(
                text = "$size",
                onClick = { bakeSize = size },
                active = bakeSize == size,
                modifier = Modifier.weight(1f),
                height = 22
            )
        }
    }
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        for (kind in 0..1) {
            FlatButton(
                text = BAKE_KIND_NAMES[kind],
                onClick = { vm.bakePaintTexture(kind, bakeSize) },
                modifier = Modifier.weight(1f),
                height = 24
            )
        }
    }
    Spacer(Modifier.height(3.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        for (kind in 2..3) {
            FlatButton(
                text = BAKE_KIND_NAMES[kind],
                onClick = { vm.bakePaintTexture(kind, bakeSize) },
                modifier = Modifier.weight(1f),
                height = 24
            )
        }
    }
    Spacer(Modifier.height(3.dp))
    Text(
        text = "O bake gera uma imagem crua a partir das UVs do objeto ativo: cor, normal em espaço tangente, oclusão por raios e iluminação das luzes da cena. Atribua a imagem no material.",
        style = MaterialTheme.typography.labelSmall,
        color = Kz.Muted
    )
    Spacer(Modifier.height(6.dp))
    Text(
        text = "Arraste um dedo sobre a malha para pintar. Dois dedos giram, movem e aproximam a câmera. Cada pincelada vira um passo no desfazer.",
        style = MaterialTheme.typography.labelSmall,
        color = Kz.PaperDim
    )

    if (renameIndex >= 0) {
        Dialog(onDismissRequest = { renameIndex = -1 }) {
            Surface(
                shape = FlatShape,
                color = Kz.Panel,
                border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
                modifier = Modifier.width(300.dp)
            ) {
                Column {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(Kz.InkLift)
                            .padding(horizontal = 12.dp, vertical = 8.dp)
                    ) {
                        Text("Renomear camada de pintura", style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                    }
                    HDivider()
                    Column(modifier = Modifier.padding(12.dp)) {
                        KzTextField(
                            value = renameText,
                            onValueChange = { renameText = it.take(32) },
                            placeholder = "Nome da camada"
                        )
                    }
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(start = 12.dp, end = 12.dp, bottom = 12.dp),
                        horizontalArrangement = Arrangement.End
                    ) {
                        FlatButton(text = "Cancelar", onClick = { renameIndex = -1 })
                        Spacer(Modifier.width(6.dp))
                        FlatButton(
                            text = "Renomear",
                            primary = true,
                            enabled = renameText.isNotBlank(),
                            onClick = {
                                vm.paintRenameLayer(renameIndex, renameText)
                                renameIndex = -1
                            }
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun UVProperties(vm: EditorViewModel) {
    val active = vm.scene.objects.getOrNull(vm.scene.active)
    if (active == null) {
        Text(
            text = "Nenhum objeto selecionado. Selecione uma malha na cena ou adicione uma primitiva para trabalhar com UV.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(vertical = 6.dp)
        )
        return
    }
    val data = vm.uvEditorData
    var renameIndex by remember { mutableIntStateOf(-1) }
    var renameText by remember { mutableStateOf("") }
    var seamAngle by remember { mutableFloatStateOf(45f) }
    var packMargin by remember { mutableFloatStateOf(0.01f) }
    var packRotate by remember { mutableStateOf(true) }
    var projAxis by remember { mutableIntStateOf(1) }
    var texelPixels by remember { mutableFloatStateOf(128f) }
    var texelSize by remember { mutableIntStateOf(1024) }
    val moveStep = 0.05f

    FieldLabel("Editor de UV 2D")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = if (vm.uvEditorVisible) "Fechar editor" else "Abrir editor",
            onClick = { vm.showUvEditor(!vm.uvEditorVisible) },
            active = vm.uvEditorVisible,
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Selecionar faces",
            onClick = { vm.chooseUvSelectMode(0) },
            active = vm.uvSelectMode == 0,
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Selecionar ilhas",
            onClick = { vm.chooseUvSelectMode(1) },
            active = vm.uvSelectMode == 1,
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    Spacer(Modifier.height(4.dp))
    Text(
        text = "${active.uvLayerNames.size} camada(s) · ${active.uvSeams} costuras · ${active.uvIslands} ilhas" +
            (data?.let { " · ${it.selectedFaces} faces" } ?: ""),
        style = MaterialTheme.typography.labelSmall,
        color = Kz.PaperDim
    )
    if (data != null) {
        Text(
            text = "Esticamento máx. ${formatDecimal(data.maxStretch, 2)} · sobreposição ${data.overlapFaces} faces · densidade ${data.texelDensity} px/un",
            style = MaterialTheme.typography.labelSmall,
            color = if (data.overlapFaces > 0) Kz.Ember else Kz.Muted
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Camadas UV")
    Spacer(Modifier.height(4.dp))
    if (active.uvLayerNames.isEmpty()) {
        Text(
            text = "Use uma projeção ou adicione uma camada para começar.",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted
        )
    }
    active.uvLayerNames.forEachIndexed { index, layerName ->
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .height(24.dp)
                .clip(FlatShape)
                .background(if (index == active.uvActive) Kz.PanelHigh else Color.Transparent)
                .clickable { vm.uvSetActiveLayer(index) }
                .padding(horizontal = 6.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Box(
                modifier = Modifier
                    .size(7.dp)
                    .background(if (index == active.uvActive) Kz.Ember else Kz.MutedDark, FlatShape)
            )
            Spacer(Modifier.width(6.dp))
            Text(
                text = layerName,
                style = MaterialTheme.typography.labelMedium,
                color = if (index == active.uvActive) Kz.Paper else Kz.PaperDim,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f)
            )
            IconButton(
                kind = KIconKind.Trash,
                onClick = { vm.uvRemoveLayer(index) },
                enabled = active.uvLayerNames.size > 1,
                boxSize = 20,
                iconSize = 11,
                label = "Remover camada UV"
            )
        }
    }
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "+ Copiar",
            onClick = { vm.uvAddLayer(true) },
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "+ Vazia",
            onClick = { vm.uvAddLayer(false) },
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Renomear",
            onClick = {
                renameIndex = active.uvActive
                renameText = active.uvLayerNames.getOrElse(active.uvActive) { "UVMap" }
            },
            enabled = active.uvLayerNames.isNotEmpty(),
            modifier = Modifier.weight(1f),
            height = 24
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Costuras")
    Spacer(Modifier.height(4.dp))
    LabeledSlider(
        label = "Ângulo",
        value = seamAngle,
        valueRange = 10f..150f,
        display = { "${it.roundToInt()}°" },
        onValueChange = { seamAngle = it },
        onCommit = {}
    )
    Spacer(Modifier.height(3.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Marcar por ângulo",
            onClick = { vm.uvMarkSharpSeams(seamAngle) },
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Limpar",
            onClick = { vm.uvClearSeams() },
            enabled = active.uvSeams > 0,
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    Spacer(Modifier.height(3.dp))
    Text(
        text = "Marque arestas no modo Aresta para costurar ou soldar.",
        style = MaterialTheme.typography.labelSmall,
        color = Kz.Muted
    )
    Spacer(Modifier.height(3.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Costurar",
            onClick = { vm.uvStitch() },
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Soldar",
            onClick = { vm.uvWeld() },
            modifier = Modifier.weight(1f),
            height = 24
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Desdobrar")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(text = "Ângulo", onClick = { vm.uvUnwrap(0) }, modifier = Modifier.weight(1f), height = 24)
        FlatButton(text = "Conformal", onClick = { vm.uvUnwrap(1) }, modifier = Modifier.weight(1f), height = 24)
        FlatButton(text = "Mín. esticamento", onClick = { vm.uvUnwrap(2) }, modifier = Modifier.weight(1f), height = 24)
    }
    Spacer(Modifier.height(3.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Projetar da vista",
            onClick = { vm.uvProjectFromView() },
            modifier = Modifier.weight(1f),
            height = 24
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Projeções")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(text = "Eixo", style = MaterialTheme.typography.labelSmall, color = Kz.Muted)
        listOf("X", "Y", "Z").forEachIndexed { index, label ->
            FlatButton(
                text = label,
                onClick = { projAxis = index },
                active = projAxis == index,
                modifier = Modifier.width(28.dp),
                height = 22
            )
        }
        Spacer(Modifier.weight(1f))
    }
    Spacer(Modifier.height(3.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(text = "Cubo", onClick = { vm.uvProject(0, 1f, projAxis) }, modifier = Modifier.weight(1f), height = 24)
        FlatButton(text = "Cilindro", onClick = { vm.uvProject(1, 1f, projAxis) }, modifier = Modifier.weight(1f), height = 24)
        FlatButton(text = "Esfera", onClick = { vm.uvProject(2, 1f, projAxis) }, modifier = Modifier.weight(1f), height = 24)
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Empacotar ilhas")
    Spacer(Modifier.height(4.dp))
    LabeledSlider(
        label = "Margem",
        value = packMargin,
        valueRange = 0f..0.05f,
        display = { formatDecimal(it, 3) },
        onValueChange = { packMargin = it },
        onCommit = {}
    )
    Spacer(Modifier.height(3.dp))
    Row(verticalAlignment = Alignment.CenterVertically) {
        KzCheckbox(checked = packRotate, onCheckedChange = { packRotate = it })
        Spacer(Modifier.width(5.dp))
        Text(text = "Girar ilhas", style = MaterialTheme.typography.labelSmall, color = Kz.PaperDim)
        Spacer(Modifier.weight(1f))
        FlatButton(
            text = "Empacotar",
            onClick = { vm.uvPack(packMargin, packRotate) },
            primary = true,
            modifier = Modifier.width(96.dp),
            height = 24
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Densidade de texel")
    Spacer(Modifier.height(4.dp))
    LabeledSlider(
        label = "Pixels/un",
        value = texelPixels,
        valueRange = 32f..512f,
        display = { "${it.roundToInt()}" },
        onValueChange = { texelPixels = it },
        onCommit = {}
    )
    Spacer(Modifier.height(3.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        listOf(256, 512, 1024, 2048).forEach { size ->
            FlatButton(
                text = "$size",
                onClick = { texelSize = size },
                active = texelSize == size,
                modifier = Modifier.weight(1f),
                height = 22
            )
        }
    }
    Spacer(Modifier.height(3.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Aplicar",
            onClick = { vm.uvSetTexelDensity(texelPixels, texelSize.toFloat()) },
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Copiar para todas",
            onClick = { vm.uvCopyTexelDensity(true) },
            modifier = Modifier.weight(1f),
            height = 24
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Transformar")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(text = "U −", onClick = { vm.uvTransform(0, -moveStep, 0) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "U +", onClick = { vm.uvTransform(0, moveStep, 0) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "V −", onClick = { vm.uvTransform(0, -moveStep, 1) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "V +", onClick = { vm.uvTransform(0, moveStep, 1) }, modifier = Modifier.weight(1f), height = 22)
    }
    Spacer(Modifier.height(3.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(text = "Girar −45°", onClick = { vm.uvTransform(2, -45f, 0) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "Girar +45°", onClick = { vm.uvTransform(2, 45f, 0) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "Escalar 0,9", onClick = { vm.uvTransform(3, 0.9f, 0) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "Escalar 1,1", onClick = { vm.uvTransform(3, 1.1f, 0) }, modifier = Modifier.weight(1f), height = 22)
    }
    Spacer(Modifier.height(3.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(text = "Espelhar U", onClick = { vm.uvMirror(0) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "Espelhar V", onClick = { vm.uvMirror(1) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "Distribuir U", onClick = { vm.uvDistribute(0) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "Distribuir V", onClick = { vm.uvDistribute(1) }, modifier = Modifier.weight(1f), height = 22)
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Alinhar ilhas")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(text = "Esq.", onClick = { vm.uvAlign(0, 0) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "Centro U", onClick = { vm.uvAlign(0, 1) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "Dir.", onClick = { vm.uvAlign(0, 2) }, modifier = Modifier.weight(1f), height = 22)
    }
    Spacer(Modifier.height(3.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(text = "Base", onClick = { vm.uvAlign(1, 0) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "Centro V", onClick = { vm.uvAlign(1, 1) }, modifier = Modifier.weight(1f), height = 22)
        FlatButton(text = "Topo", onClick = { vm.uvAlign(1, 2) }, modifier = Modifier.weight(1f), height = 22)
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Exportar layout de UV")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "SVG",
            onClick = { vm.exportUVLayout(png = false, size = texelSize, transparent = false) },
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "PNG transparente",
            onClick = { vm.exportUVLayout(png = true, size = texelSize, transparent = true) },
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    Spacer(Modifier.height(3.dp))
    Text(
        text = "O layout usa a camada ativa e vai para Downloads/CaligoModeler.",
        style = MaterialTheme.typography.labelSmall,
        color = Kz.Muted
    )
    Spacer(Modifier.height(6.dp))

    if (renameIndex >= 0) {
        Dialog(onDismissRequest = { renameIndex = -1 }) {
            Surface(
                shape = FlatShape,
                color = Kz.Panel,
                border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
                modifier = Modifier.width(300.dp)
            ) {
                Column {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(Kz.InkLift)
                            .padding(horizontal = 12.dp, vertical = 8.dp)
                    ) {
                        Text("Renomear camada UV", style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                    }
                    HDivider()
                    Column(modifier = Modifier.padding(12.dp)) {
                        KzTextField(
                            value = renameText,
                            onValueChange = { renameText = it.take(32) },
                            placeholder = "Nome da camada"
                        )
                    }
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(start = 12.dp, end = 12.dp, bottom = 12.dp),
                        horizontalArrangement = Arrangement.End
                    ) {
                        FlatButton(text = "Cancelar", onClick = { renameIndex = -1 })
                        Spacer(Modifier.width(6.dp))
                        FlatButton(
                            text = "Renomear",
                            primary = true,
                            enabled = renameText.isNotBlank(),
                            onClick = {
                                vm.uvRenameLayer(renameIndex, renameText)
                                renameIndex = -1
                            }
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun PropTabButton(icon: KIconKind, label: String, active: Boolean, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .size(28.dp)
            .clip(FlatShape)
            .background(if (active) Kz.Panel else Color.Transparent)
            .clickable(onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        KIcon(kind = icon, tint = if (active) Kz.Ember else Kz.Muted, size = 15)
    }
}

@Composable
private fun ObjectProperties(vm: EditorViewModel) {
    val active = vm.scene.objects.getOrNull(vm.scene.active)
    if (active == null) {
        Text(
            text = "Nenhum objeto selecionado. Selecione um objeto na cena ou adicione uma primitiva.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(vertical = 6.dp)
        )
        return
    }
    var nameText by remember(active.name) { mutableStateOf(active.name) }
    FieldLabel("Nome")
    Spacer(Modifier.height(3.dp))
    Row(verticalAlignment = Alignment.CenterVertically) {
        KzTextField(
            value = nameText,
            onValueChange = { nameText = it.take(32) },
            modifier = Modifier.weight(1f)
        )
        if (nameText.trim() != active.name && nameText.isNotBlank()) {
            Spacer(Modifier.width(4.dp))
            IconButton(
                kind = KIconKind.Check,
                onClick = { vm.renameActiveObject(nameText) },
                boxSize = 24,
                iconSize = 13,
                background = Kz.Blue,
                tint = Kz.Paper,
                label = "Aplicar nome"
            )
        }
    }

    if (active.isArmature) {
        Spacer(Modifier.height(10.dp))
        FieldLabel("Armadura")
        Spacer(Modifier.height(4.dp))
        Text(
            text = "${active.boneCount} ossos${if (active.poseMode) " · Pose ativa" else ""}",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted
        )
        Spacer(Modifier.height(4.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            FlatButton(
                text = "Adicionar osso",
                onClick = { vm.addBone() },
                modifier = Modifier.weight(1f),
                height = 24
            )
            FlatButton(
                text = if (active.poseMode) "Sair da pose" else "Modo Pose",
                onClick = { vm.toggleArmaturePose() },
                modifier = Modifier.weight(1f),
                height = 24
            )
        }
        var actionMenu by remember { mutableStateOf(false) }
        var creatingAction by remember(vm.scene.active, active.name) { mutableStateOf(false) }
        var actionName by remember(vm.scene.active, active.name) { mutableStateOf("") }
        var actionError by remember(vm.scene.active, active.name) { mutableStateOf("") }
        val actionNameFocus = remember { FocusRequester() }
        val submitAction = {
            val name = actionName.trim { it.code <= 0x20 }
            val actions = vm.scene.objects.getOrNull(vm.scene.active)?.actions.orEmpty()
            actionError = when {
                name.isEmpty() -> "O nome não pode ficar vazio."
                actions.any { it.name == name } -> "Já existe uma ação com esse nome nesta armadura."
                else -> if (vm.createArmatureAction(name) >= 0) {
                    creatingAction = false
                    actionName = ""
                    ""
                } else "Não foi possível criar a ação."
            }
            if (actionError.isNotEmpty()) actionNameFocus.requestFocus()
        }
        LaunchedEffect(creatingAction) {
            if (creatingAction) actionNameFocus.requestFocus()
        }
        Spacer(Modifier.height(8.dp))
        FieldLabel("Ações")
        Spacer(Modifier.height(4.dp))
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            Box(modifier = Modifier.weight(1f)) {
                val selectedAction = active.actions.getOrNull(active.activeAction)
                FlatButton(
                    text = selectedAction?.let { "${it.name} · ${it.frameStart}–${it.frameEnd} · ${it.fps} FPS" }
                        ?: "Selecionar ação",
                    onClick = { actionMenu = true },
                    modifier = Modifier.fillMaxWidth().semantics {
                        role = Role.Button
                        contentDescription = selectedAction?.let { "Ação ativa ${it.name}, quadros ${it.frameStart} a ${it.frameEnd}, ${it.fps} quadros por segundo" }
                            ?: "Selecionar ação"
                        stateDescription = selectedAction?.name ?: "Nenhuma ação ativa"
                    },
                    enabled = active.actions.isNotEmpty(),
                    height = 26
                )
                DropdownMenu(
                    expanded = actionMenu,
                    onDismissRequest = { actionMenu = false },
                    modifier = Modifier.background(Kz.Panel)
                ) {
                    active.actions.forEachIndexed { index, action ->
                        DropdownMenuItem(
                            text = {
                                Column {
                                    Text(action.name, color = Kz.Paper)
                                    Text(
                                        "${action.frameStart}–${action.frameEnd} · ${action.fps} FPS · ${action.tracks.size} canais · ${action.keyCount} chaves",
                                        color = Kz.Muted,
                                        style = MaterialTheme.typography.labelSmall
                                    )
                                }
                            },
                            onClick = {
                                actionMenu = false
                                vm.selectArmatureAction(index)
                            }
                        )
                    }
                }
            }
            FlatButton(
                text = if (creatingAction) "Cancelar" else "Criar ação",
                onClick = {
                    creatingAction = !creatingAction
                    actionError = ""
                },
                enabled = active.actions.size < 120 || creatingAction,
                height = 26,
                modifier = Modifier.semantics { role = Role.Button }
            )
        }
        if (active.actions.isEmpty()) {
            Text("Sem ações. Crie uma para começar.", color = Kz.Muted, style = MaterialTheme.typography.labelSmall)
        } else if (active.actions.getOrNull(active.activeAction)?.keyCount == 0) {
            Text("Ação vazia", color = Kz.PaperDim, style = MaterialTheme.typography.labelSmall)
        }
        if (active.actions.size >= 120) {
            Text("Limite de 120 ações atingido.", color = Kz.Muted, style = MaterialTheme.typography.labelSmall)
        }
        if (creatingAction) {
            Spacer(Modifier.height(4.dp))
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                var nameFocused by remember { mutableStateOf(false) }
                KzTextField(
                    value = actionName,
                    onValueChange = { actionName = it; actionError = "" },
                    placeholder = "Nome da ação",
                    modifier = Modifier
                        .weight(1f)
                        .focusRequester(actionNameFocus)
                        .onFocusChanged { nameFocused = it.isFocused }
                        .onKeyEvent { event ->
                            if (event.type == KeyEventType.KeyUp && event.key == Key.Enter) {
                                submitAction()
                                true
                            } else false
                        }
                        .then(if (nameFocused) Modifier.border(1.dp, Kz.Ember, FlatShape) else Modifier)
                        .semantics {
                            contentDescription = "Nome da nova ação"
                            if (actionError.isNotEmpty()) {
                                liveRegion = LiveRegionMode.Assertive
                                stateDescription = actionError
                            }
                        }
                )
                FlatButton(
                    text = "Criar",
                    onClick = submitAction,
                    height = 26,
                    modifier = Modifier.semantics { role = Role.Button }
                )
            }
            if (actionError.isNotEmpty()) {
                Text(
                    actionError,
                    color = Kz.Paper,
                    style = MaterialTheme.typography.labelSmall,
                    modifier = Modifier.semantics { liveRegion = LiveRegionMode.Assertive }
                )
            }
        }
        val selectedBone = active.bones.getOrNull(vm.scene.selectedBone)
        if (selectedBone != null) {
            Spacer(Modifier.height(6.dp))
            Text("Osso: ${selectedBone.name}", style = MaterialTheme.typography.labelSmall, color = Kz.PaperDim)
            var rx by remember(selectedBone.rotation[0]) { mutableStateOf(selectedBone.rotation[0].toString()) }
            var ry by remember(selectedBone.rotation[1]) { mutableStateOf(selectedBone.rotation[1].toString()) }
            var rz by remember(selectedBone.rotation[2]) { mutableStateOf(selectedBone.rotation[2].toString()) }
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                KzTextField(value = rx, onValueChange = { rx = it }, modifier = Modifier.weight(1f), placeholder = "X")
                KzTextField(value = ry, onValueChange = { ry = it }, modifier = Modifier.weight(1f), placeholder = "Y")
                KzTextField(value = rz, onValueChange = { rz = it }, modifier = Modifier.weight(1f), placeholder = "Z")
                FlatButton(
                    text = "Aplicar",
                    onClick = {
                        vm.setActiveBoneRotation(
                            vm.scene.selectedBone,
                            floatArrayOf(rx.toFloatOrNull() ?: 0f, ry.toFloatOrNull() ?: 0f, rz.toFloatOrNull() ?: 0f)
                        )
                    },
                    height = 24
                )
            }
        }
        Spacer(Modifier.height(4.dp))
        var frameText by remember(active.currentFrame) { mutableStateOf(active.currentFrame.toString()) }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            KzTextField(
                value = frameText,
                onValueChange = { frameText = it.filter(Char::isDigit).take(4) },
                modifier = Modifier.weight(1f)
            )
            FlatButton(
                text = "Ir ao quadro",
                onClick = { frameText.toIntOrNull()?.let(vm::setCurrentFrame) },
                modifier = Modifier.weight(1f),
                height = 24
            )
            FlatButton(
                text = "Inserir chave",
                onClick = { vm.insertBoneKeyframe(vm.scene.selectedBone, active.currentFrame) },
                modifier = Modifier.weight(1f),
                enabled = active.activeAction in active.actions.indices && vm.scene.selectedBone in active.bones.indices,
                height = 24
            )
        }
    }

    if (active.isText) {
        Spacer(Modifier.height(10.dp))
        FieldLabel("Texto 3D")
        Spacer(Modifier.height(3.dp))
        var textValue by remember(active.textValue) { mutableStateOf(active.textValue) }
        Row(verticalAlignment = Alignment.CenterVertically) {
            KzTextField(
                value = textValue,
                onValueChange = { textValue = it.take(256) },
                modifier = Modifier.weight(1f)
            )
            if (textValue != active.textValue) {
                Spacer(Modifier.width(4.dp))
                IconButton(
                    kind = KIconKind.Check,
                    onClick = { vm.setActiveText(textValue) },
                    boxSize = 24,
                    iconSize = 13,
                    background = Kz.Blue,
                    tint = Kz.Paper,
                    label = "Aplicar texto"
                )
            }
        }
        Text(
            text = "Edite o conteúdo e aplique para reconstruir os traços.",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            modifier = Modifier.padding(top = 3.dp)
        )
        Spacer(Modifier.height(5.dp))
        var textSize by remember(active.textSize) { mutableFloatStateOf(active.textSize) }
        LabeledSlider(
            label = "Tamanho",
            value = textSize,
            valueRange = 0.1f..10.0f,
            display = { formatDecimal(it, 1) },
            onValueChange = { textSize = it },
            onCommit = { vm.setActiveText(active.textValue, textSize) }
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Transformação")
    Spacer(Modifier.height(4.dp))
    TransformRow(
        caption = "Posição",
        values = active.pos,
        onCommit = { axis, x ->
            val next = active.pos.copyOf()
            next[axis] = x
            vm.setActiveTransform(next, active.rot.copyOf(), active.scale.copyOf())
        }
    )
    Spacer(Modifier.height(3.dp))
    TransformRow(
        caption = "Rotação",
        values = active.rot,
        onCommit = { axis, x ->
            val next = active.rot.copyOf()
            next[axis] = x
            vm.setActiveTransform(active.pos.copyOf(), next, active.scale.copyOf())
        }
    )
    Spacer(Modifier.height(3.dp))
    TransformRow(
        caption = "Escala",
        values = active.scale,
        onCommit = { axis, x ->
            val next = active.scale.copyOf()
            next[axis] = x
            vm.setActiveTransform(active.pos.copyOf(), active.rot.copyOf(), next)
        }
    )
    Spacer(Modifier.height(5.dp))
    Row(verticalAlignment = Alignment.CenterVertically) {
        FlatButton(
            text = "Limpar transformação",
            onClick = { vm.resetActiveTransform() },
            modifier = Modifier.weight(1f)
        )
    }
    Spacer(Modifier.height(5.dp))
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(
            text = "Dimensões",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            fontSize = 9.5.sp
        )
        Spacer(Modifier.weight(1f))
        val dims = vm.scene.dims
        Text(
            text = "${formatDecimal(dims.getOrElse(0) { 0f }, 2)} × ${formatDecimal(dims.getOrElse(1) { 0f }, 2)} × ${formatDecimal(dims.getOrElse(2) { 0f }, 2)}",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.PaperDim,
            fontSize = 9.5.sp
        )
    }
    Spacer(Modifier.height(10.dp))
    FieldLabel("Sombreamento")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        val shadingOptions = listOf("Plano", "Automático", "Suave")
        shadingOptions.forEachIndexed { index, label ->
            FlatButton(
                text = label,
                onClick = { vm.setShading(index) },
                active = active.shading == index,
                modifier = Modifier.weight(1f),
                height = 24
            )
        }
    }
    Spacer(Modifier.height(10.dp))
    FieldLabel("Cor do objeto")
    Spacer(Modifier.height(4.dp))
    var pickerOpen by remember { mutableStateOf(false) }
    var pickerOriginal by remember { mutableStateOf<String?>(null) }
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(28.dp)
            .clip(FlatShape)
            .background(Kz.PanelHigh)
            .clickable {
                pickerOriginal = active.colorHex
                pickerOpen = true
            }
            .padding(horizontal = 5.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            modifier = Modifier
                .size(18.dp)
                .background(
                    Color(android.graphics.Color.parseColor(active.colorHex)),
                    FlatShape
                )
                .border(1.dp, Kz.Border, FlatShape)
        )
        Spacer(Modifier.width(6.dp))
        Text(
            text = active.colorHex.uppercase(),
            style = androidx.compose.ui.text.TextStyle(
                fontFamily = PlexMono,
                fontWeight = FontWeight.Medium,
                fontSize = 11.sp,
                color = Kz.Paper
            ),
            maxLines = 1,
            modifier = Modifier.weight(1f)
        )
        Text(
            text = "Escolher...",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            maxLines = 1
        )
    }
    Spacer(Modifier.height(4.dp))
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        Text(
            text = "Recentes",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            maxLines = 1
        )
        Spacer(Modifier.width(2.dp))
        vm.recentColors.take(6).forEach { hex ->
            ColorSwatch(
                hex = hex,
                selected = active.colorHex.equals(hex, ignoreCase = true),
                onClick = {
                    vm.setObjectColor(hex)
                    vm.addRecentColor(hex)
                },
                size = 18
            )
        }
    }
    if (pickerOpen && pickerOriginal != null) {
        val original = pickerOriginal ?: active.colorHex
        ColorPickerDialog(
            initialHex = original,
            recent = vm.recentColors,
            onPreview = { hex -> vm.setObjectColor(hex) },
            onConfirm = { hex ->
                vm.setObjectColor(hex)
                vm.addRecentColor(hex)
                pickerOpen = false
                pickerOriginal = null
            },
            onDismiss = {
                vm.setObjectColor(original)
                pickerOpen = false
                pickerOriginal = null
            }
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Material")
    Spacer(Modifier.height(2.dp))
    var rough by remember(active.name, active.roughness) { mutableFloatStateOf(active.roughness) }
    var metal by remember(active.name, active.metalness) { mutableFloatStateOf(active.metalness) }
    LabeledSlider(
        label = "Rugosidade",
        value = rough,
        valueRange = 0f..1f,
        display = { formatDecimal(it, 2) },
        onValueChange = { rough = it },
        onCommit = { vm.setMaterial(rough, metal) }
    )
    LabeledSlider(
        label = "Metalicidade",
        value = metal,
        valueRange = 0f..1f,
        display = { formatDecimal(it, 2) },
        onValueChange = { metal = it },
        onCommit = { vm.setMaterial(rough, metal) }
    )

    Spacer(Modifier.height(8.dp))
    KzCheckbox(
        checked = active.visible,
        onCheckedChange = { vm.toggleVisibility(vm.scene.active) },
        label = "Visível na cena"
    )

    Spacer(Modifier.height(10.dp))
    HDivider()
    Spacer(Modifier.height(8.dp))
    FieldLabel("Materiais (${active.matCount})")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "+ Slot",
            onClick = { vm.addMaterialSlot() },
            icon = KIconKind.Plus,
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Remover último",
            onClick = { vm.removeMaterialSlot(active.matCount - 1) },
            enabled = active.matCount > 1,
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    Spacer(Modifier.height(4.dp))
    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
        val activeSlot = active.matSlot.coerceIn(0, (active.matCount - 1).coerceAtLeast(0))
        for (slot in 0 until active.matCount) {
            val mat = active.materials.getOrNull(slot)
            val hex = mat?.colorHex ?: active.colorHex
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                Box(
                    modifier = Modifier
                        .size(16.dp)
                        .background(Color(android.graphics.Color.parseColor(hex)), FlatShape)
                        .border(1.dp, Kz.Border, FlatShape)
                )
                FlatButton(
                    text = "Slot ${slot + 1}",
                    onClick = { vm.setActiveMaterialSlot(slot) },
                    active = activeSlot == slot,
                    modifier = Modifier.weight(1f),
                    height = 22
                )
            }
        }
    }
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Atribuir ao objeto",
            onClick = { vm.assignMaterialSlot(active.matSlot, false) },
            modifier = Modifier.weight(1f),
            height = 22
        )
        FlatButton(
            text = "Às faces",
            onClick = { vm.assignMaterialSlot(active.matSlot, true) },
            modifier = Modifier.weight(1f),
            height = 22
        )
    }
    val activeMat = active.materials.getOrNull(active.matSlot)
    if (activeMat != null) {
        Spacer(Modifier.height(4.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            vm.recentColors.take(6).forEach { hex ->
                ColorSwatch(
                    hex = hex,
                    selected = activeMat.colorHex.equals(hex, true),
                    onClick = { vm.setMaterialSlotColor(active.matSlot, hex) },
                    size = 18
                )
            }
        }
        var slotRough by remember(active.matSlot, activeMat.roughness) { mutableFloatStateOf(activeMat.roughness) }
        var slotMetal by remember(active.matSlot, activeMat.metalness) { mutableFloatStateOf(activeMat.metalness) }
        LabeledSlider(
            label = "Rugosidade",
            value = slotRough,
            valueRange = 0f..1f,
            display = { formatDecimal(it, 2) },
            onValueChange = { slotRough = it },
            onCommit = { vm.setMaterialSlotRoughness(active.matSlot, slotRough) }
        )
        LabeledSlider(
            label = "Metalicidade",
            value = slotMetal,
            valueRange = 0f..1f,
            display = { formatDecimal(it, 2) },
            onValueChange = { slotMetal = it },
            onCommit = { vm.setMaterialSlotMetalness(active.matSlot, slotMetal) }
        )
        Spacer(Modifier.height(4.dp))
        MaterialAdvancedSection(vm = vm, mat = activeMat, slot = active.matSlot)
    }

    Spacer(Modifier.height(8.dp))
    FlatButton(
        text = if (active.hasUV) "Regenerar UV em caixa" else "Gerar UV em caixa",
        onClick = { vm.generateBoxUVs() },
        modifier = Modifier.fillMaxWidth(),
        height = 24
    )

    if (vm.scene.mode == MODE_EDGE) {
        Spacer(Modifier.height(8.dp))
        FieldLabel("Marcas de aresta")
        Spacer(Modifier.height(4.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            FlatButton(
                text = "Costura",
                onClick = { vm.toggleEdgeSeam() },
                modifier = Modifier.weight(1f),
                height = 22
            )
            FlatButton(
                text = "Viva",
                onClick = { vm.toggleEdgeSharp() },
                modifier = Modifier.weight(1f),
                height = 22
            )
            FlatButton(
                text = "Limpar",
                onClick = { vm.clearEdgeMarks() },
                modifier = Modifier.weight(1f),
                height = 22
            )
        }
        Spacer(Modifier.height(3.dp))
        var crease by remember { mutableFloatStateOf(0.5f) }
        LabeledSlider(
            label = "Crease",
            value = crease,
            valueRange = 0f..1f,
            display = { formatDecimal(it, 2) },
            onValueChange = { crease = it },
            onCommit = { vm.setEdgeCrease(crease) }
        )
        var bevelWeight by remember { mutableFloatStateOf(0.5f) }
        LabeledSlider(
            label = "Bisel",
            value = bevelWeight,
            valueRange = 0f..1f,
            display = { formatDecimal(it, 2) },
            onValueChange = { bevelWeight = it },
            onCommit = { vm.setEdgeBevelWeight(bevelWeight) }
        )
    }

    Spacer(Modifier.height(8.dp))
    Row(verticalAlignment = Alignment.CenterVertically) {
        FieldLabel("Grupos de vértices (${active.groups})", Modifier.weight(1f))
        FlatButton(
            text = "+ Grupo",
            onClick = { vm.addVertexGroup() },
            icon = KIconKind.Plus,
            height = 22
        )
    }
    if (active.groupNames.isEmpty()) {
        Spacer(Modifier.height(2.dp))
        Text(
            text = "Grupos guardam pesos por vértice para seleção e deformação.",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted
        )
    } else {
        Spacer(Modifier.height(3.dp))
        Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
            active.groupNames.forEachIndexed { index, name ->
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    FlatButton(
                        text = "Atribuir a $name",
                        onClick = { vm.assignVertexGroup(index) },
                        modifier = Modifier.weight(1f),
                        height = 22
                    )
                    IconButton(
                        kind = KIconKind.Trash,
                        onClick = { vm.removeVertexGroup(index) },
                        boxSize = 20,
                        iconSize = 11,
                        tint = Kz.Muted,
                        label = "Remover grupo"
                    )
                }
            }
        }
    }

    Spacer(Modifier.height(8.dp))
    FieldLabel("Hierarquia")
    Spacer(Modifier.height(3.dp))
    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
        val others = vm.scene.objects.withIndex().filter { it.index != vm.scene.active }
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            FlatButton(
                text = "Sem pai",
                onClick = { vm.setActiveObjectParent(-1) },
                active = active.parent < 0,
                modifier = Modifier.weight(1f),
                height = 22
            )
            others.forEach { entry ->
                FlatButton(
                    text = entry.value.name,
                    onClick = { vm.setActiveObjectParent(entry.index) },
                    active = active.parent == entry.index,
                    modifier = Modifier.weight(1f),
                    height = 22
                )
            }
        }
    }
}

@Composable
private fun TransformRow(
    caption: String,
    values: FloatArray,
    onCommit: (Int, Float) -> Unit
) {
    Column(modifier = Modifier.fillMaxWidth()) {
        Text(
            text = caption,
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            fontSize = 9.5.sp,
            maxLines = 1
        )
        Spacer(Modifier.height(2.dp))
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(3.dp)
        ) {
            for (axis in 0..2) {
                TransformNumberField(
                    label = AXIS_NAMES[axis + 1],
                    value = values[axis],
                    modifier = Modifier.weight(1f),
                    onCommit = { onCommit(axis, it) }
                )
            }
        }
    }
}

private fun formatEditNumber(value: Float): String {
    val rounded = (value * 1000f).roundToInt() / 1000f
    if (rounded == 0f) return "0"
    val whole = rounded.roundToInt()
    if (kotlin.math.abs(rounded - whole.toFloat()) < 0.0005f) return whole.toString()
    return String.format(Locale.US, "%.3f", rounded).trimEnd('0').trimEnd('.')
}

@Composable
private fun TransformNumberField(
    label: String,
    value: Float,
    modifier: Modifier = Modifier,
    onCommit: (Float) -> Unit
) {
    var text by remember(value) { mutableStateOf(formatEditNumber(value)) }
    var focused by remember { mutableStateOf(false) }
    val focusManager = LocalFocusManager.current
    fun parse(): Float? = text.trim().replace(',', '.').toFloatOrNull()

    Row(
        modifier = modifier
            .height(24.dp)
            .background(Kz.Input, FlatShape)
            .padding(horizontal = 4.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
            color = Kz.Muted,
            fontSize = 9.sp
        )
        Spacer(Modifier.width(3.dp))
        BasicTextField(
            value = text,
            onValueChange = { raw ->
                text = raw.filter { it.isDigit() || it == '.' || it == ',' || it == '-' }.take(9)
            },
            modifier = Modifier
                .weight(1f)
                .onFocusChanged { state ->
                    if (focused && !state.isFocused) {
                        val parsed = parse()
                        if (parsed != null) {
                            text = formatEditNumber(parsed)
                            onCommit(parsed)
                        } else {
                            text = formatEditNumber(value)
                        }
                    }
                    focused = state.isFocused
                },
            singleLine = true,
            textStyle = TextStyle(
                fontFamily = PlexMono,
                fontWeight = FontWeight.Medium,
                fontSize = 10.sp,
                color = Kz.Paper
            ),
            cursorBrush = SolidColor(Kz.Ember),
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Text, imeAction = ImeAction.Done),
            keyboardActions = KeyboardActions(onDone = { focusManager.clearFocus() }),
            decorationBox = { inner ->
                Box(contentAlignment = Alignment.CenterStart) { inner() }
            }
        )
    }
}

@Composable
private fun ModifierProperties(vm: EditorViewModel) {
    val active = vm.scene.objects.getOrNull(vm.scene.active)
    if (active == null) {
        Text(
            text = "Selecione um objeto para adicionar modificadores.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(vertical = 6.dp)
        )
        return
    }
    if (active.modifiers.isEmpty()) {
        Text(
            text = "Nenhum modificador. Os modificadores alteram a malha sem apagar a geometria base.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(bottom = 8.dp)
        )
    }
    if (active.modifiers.isNotEmpty()) {
        FlatButton(
            text = "Aplicar todos os modificadores",
            onClick = { vm.applyModifiers() },
            icon = KIconKind.Check,
            modifier = Modifier.fillMaxWidth(),
            height = 24
        )
        Spacer(Modifier.height(6.dp))
    }
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        active.modifiers.forEachIndexed { index, modifier ->
            ModifierPanel(vm, index, modifier, active.modifiers.size)
        }
    }
    Spacer(Modifier.height(8.dp))
    FieldLabel("Adicionar modificador")
    Spacer(Modifier.height(4.dp))
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        for (type in MODIFIER_NAMES.indices) {
            FlatButton(
                text = MODIFIER_NAMES[type],
                onClick = { vm.addModifier(type) },
                modifier = Modifier.fillMaxWidth(),
                icon = KIconKind.Plus,
                height = 24
            )
        }
    }
    Spacer(Modifier.height(8.dp))
    FieldLabel("Copiar pilha para outro objeto")
    Spacer(Modifier.height(4.dp))
    val copyTargets = vm.scene.objects.withIndex().filter { it.index != vm.scene.active }
    if (copyTargets.isEmpty()) {
        Text(
            text = "Adicione outro objeto para receber esta pilha.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted
        )
    } else {
        Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
            copyTargets.forEach { entry ->
                FlatButton(
                    text = entry.value.name,
                    onClick = { vm.copyModifiersToObject(entry.index) },
                    modifier = Modifier.fillMaxWidth(),
                    height = 22
                )
            }
        }
    }
    Spacer(Modifier.height(8.dp))
    Row(verticalAlignment = Alignment.CenterVertically) {
        FieldLabel("Presets (${vm.scene.modifierPresets.size})", Modifier.weight(1f))
        FlatButton(
            text = "Salvar pilha como preset",
            onClick = { vm.saveModifierPreset("") },
            icon = KIconKind.Plus,
            height = 22
        )
    }
    Spacer(Modifier.height(4.dp))
    if (vm.scene.modifierPresets.isEmpty()) {
        Text(
            text = "Nenhum preset salvo. Presets guardam a pilha inteira para reutilizar em outros objetos.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted
        )
    } else {
        Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
            vm.scene.modifierPresets.forEachIndexed { presetIndex, preset ->
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        text = preset.name,
                        style = MaterialTheme.typography.labelMedium,
                        color = Kz.Paper,
                        modifier = Modifier.weight(1f)
                    )
                    IconButton(
                        kind = KIconKind.Check,
                        onClick = { vm.applyModifierPreset(presetIndex) },
                        boxSize = 20,
                        iconSize = 12,
                        tint = Kz.Muted,
                        label = "Aplicar preset ao objeto ativo"
                    )
                    IconButton(
                        kind = KIconKind.Close,
                        onClick = { vm.deleteModifierPreset(presetIndex) },
                        boxSize = 20,
                        iconSize = 11,
                        tint = Kz.Muted,
                        label = "Remover preset"
                    )
                }
            }
        }
    }
}

@Composable
private fun ModifierPanel(vm: EditorViewModel, index: Int, modifier: ModifierUi, count: Int) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .background(Kz.PanelHigh, FlatShape)
            .padding(6.dp)
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                text = MODIFIER_NAMES.getOrElse(modifier.type) { "Modificador" },
                style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
                color = if (modifier.enabled) Kz.Paper else Kz.Muted,
                modifier = Modifier.weight(1f)
            )
            IconButton(
                kind = KIconKind.ArrowUp,
                onClick = { vm.moveModifier(index, -1) },
                enabled = index > 0,
                boxSize = 20,
                iconSize = 12,
                tint = Kz.Muted,
                label = "Mover para cima"
            )
            IconButton(
                kind = KIconKind.ArrowDown,
                onClick = { vm.moveModifier(index, 1) },
                enabled = index < count - 1,
                boxSize = 20,
                iconSize = 12,
                tint = Kz.Muted,
                label = "Mover para baixo"
            )
            Spacer(Modifier.width(2.dp))
            KzCheckbox(
                checked = modifier.enabled,
                onCheckedChange = { vm.setModifierEnabled(index, it) }
            )
            Spacer(Modifier.width(4.dp))
            IconButton(
                kind = KIconKind.Close,
                onClick = { vm.removeModifier(index) },
                boxSize = 20,
                iconSize = 11,
                tint = Kz.Muted,
                label = "Remover modificador"
            )
        }
        Spacer(Modifier.height(5.dp))
        when (modifier.type) {
            MODIFIER_MIRROR -> {
                val mask = modifier.params[0].toInt()
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    FieldLabel("Eixos", Modifier.weight(1f))
                    for (axisIndex in 0..2) {
                        val bit = 1 shl axisIndex
                        KzCheckbox(
                            checked = (mask and bit) != 0,
                            onCheckedChange = { vm.setModifierParam(index, 0, (mask xor bit).toFloat()) },
                            label = AXIS_NAMES[axisIndex + 1]
                        )
                    }
                }
                Spacer(Modifier.height(3.dp))
                KzCheckbox(
                    checked = modifier.params[1] > 0.5f,
                    onCheckedChange = { vm.setModifierParam(index, 1, if (it) 1f else 0f) },
                    label = "Cortar no plano (clipping)"
                )
            }
            MODIFIER_ARRAY -> {
                val count = modifier.params[0].toInt().coerceIn(2, 64)
                Row(verticalAlignment = Alignment.CenterVertically) {
                    FieldLabel("Cópias", Modifier.weight(1f))
                    Stepper(
                        valueText = count.toString(),
                        onMinus = { if (count > 2) vm.setModifierParam(index, 0, (count - 1).toFloat()) },
                        onPlus = { if (count < 32) vm.setModifierParam(index, 0, (count + 1).toFloat()) },
                        canMinus = count > 2,
                        canPlus = count < 32
                    )
                }
                Spacer(Modifier.height(3.dp))
                for (param in 1..3) {
                    ModifierParamSlider(
                        caption = "Deslocamento ${AXIS_NAMES[param]}",
                        value = modifier.params[param],
                        valueRange = -2f..2f,
                        onCommit = { vm.setModifierParam(index, param, it) }
                    )
                }
            }
            MODIFIER_SUBDIVISION -> {
                val viewLevel = modifier.params[0].roundToInt().coerceIn(0, 4)
                val renderLevel = modifier.params[1].roundToInt().coerceIn(0, 4)
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    FieldLabel("Viewport", Modifier.weight(1f))
                    for (option in 0..4) {
                        FlatButton(
                            text = option.toString(),
                            onClick = { vm.setModifierParam(index, 0, option.toFloat()) },
                            active = viewLevel == option,
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(3.dp))
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    FieldLabel("Render", Modifier.weight(1f))
                    for (option in 0..4) {
                        FlatButton(
                            text = option.toString(),
                            onClick = { vm.setModifierParam(index, 1, option.toFloat()) },
                            active = renderLevel == option,
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(3.dp))
                KzCheckbox(
                    checked = modifier.params[2] > 0.5f,
                    onCheckedChange = { vm.setModifierParam(index, 2, if (it) 1f else 0f) },
                    label = "Manter cantos totalmente vinculados"
                )
                Spacer(Modifier.height(3.dp))
                Text(
                    text = "O viewport usa o nível de visualização. Exportações OBJ, STL e GLB usam o nível de renderização.",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted
                )
            }
            MODIFIER_SOLIDIFY -> {
                ModifierParamSlider(
                    caption = "Espessura",
                    value = modifier.params[0],
                    valueRange = -0.5f..0.5f,
                    onCommit = { vm.setModifierParam(index, 0, it) }
                )
            }
            MODIFIER_TRIANGULATE -> {
                Text(
                    text = "Converte todas as faces em triângulos.",
                    style = MaterialTheme.typography.bodySmall,
                    color = Kz.Muted
                )
            }
            MODIFIER_BOOLEAN -> {
                val operation = modifier.params[0].roundToInt().coerceIn(0, 2)
                val operationNames = listOf("União", "Diferença", "Interseção")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    operationNames.forEachIndexed { op, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 0, op.toFloat()) },
                            active = operation == op,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                val collectionTarget = modifier.params[2].roundToInt()
                FieldLabel("Objeto alvo")
                Spacer(Modifier.height(3.dp))
                val target = modifier.params[1].roundToInt()
                val targets = vm.scene.objects.withIndex().filter { it.index != vm.scene.active }
                if (targets.isEmpty()) {
                    Text(
                        text = "Adicione outro objeto para usar como alvo da operação booleana.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.Muted
                    )
                } else {
                    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                        targets.forEach { entry ->
                            FlatButton(
                                text = entry.value.name,
                                onClick = {
                                    vm.setModifierParam(index, 2, -1f)
                                    vm.setModifierParam(index, 1, entry.index.toFloat())
                                },
                                active = collectionTarget < 0 && target == entry.index,
                                modifier = Modifier.fillMaxWidth(),
                                height = 22
                            )
                        }
                    }
                }
                Spacer(Modifier.height(4.dp))
                FieldLabel("Ou coleção inteira")
                Spacer(Modifier.height(3.dp))
                Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                    FlatButton(
                        text = "Nenhuma (usar objeto alvo)",
                        onClick = { vm.setModifierParam(index, 2, -1f) },
                        active = collectionTarget < 0,
                        modifier = Modifier.fillMaxWidth(),
                        height = 22
                    )
                    vm.scene.collections.forEachIndexed { collectionIndex, collection ->
                        FlatButton(
                            text = collection.name,
                            onClick = { vm.setModifierParam(index, 2, collectionIndex.toFloat()) },
                            active = collectionTarget == collectionIndex,
                            modifier = Modifier.fillMaxWidth(),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                var tolerance by remember(modifier.params[3]) {
                    mutableFloatStateOf(modifier.params[3].coerceIn(0f, 0.1f))
                }
                LabeledSlider(
                    label = "Tolerância",
                    value = tolerance,
                    valueRange = 0f..0.1f,
                    display = { formatDecimal(it, 4) },
                    onValueChange = { tolerance = it },
                    onCommit = { vm.setModifierParam(index, 3, tolerance) }
                )
                Spacer(Modifier.height(3.dp))
                Text(
                    text = "A diferença subtrai o alvo do objeto ativo; a interseção mantém só o volume em comum.",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted
                )
            }
            MODIFIER_BEVEL -> {
                var width by remember(modifier.params[0]) {
                    mutableFloatStateOf(modifier.params[0].coerceIn(0.001f, 0.3f))
                }
                LabeledSlider(
                    label = "Largura",
                    value = width,
                    valueRange = 0.001f..0.3f,
                    display = { formatDecimal(it, 3) },
                    onValueChange = { width = it },
                    onCommit = { vm.setModifierParam(index, 0, width) }
                )
                Spacer(Modifier.height(3.dp))
                val segments = modifier.params[1].roundToInt().coerceIn(1, 8)
                Row(verticalAlignment = Alignment.CenterVertically) {
                    FieldLabel("Segmentos", Modifier.weight(1f))
                    Stepper(
                        valueText = segments.toString(),
                        onMinus = { if (segments > 1) vm.setModifierParam(index, 1, (segments - 1).toFloat()) },
                        onPlus = { if (segments < 8) vm.setModifierParam(index, 1, (segments + 1).toFloat()) },
                        canMinus = segments > 1,
                        canPlus = segments < 8
                    )
                }
            }
            MODIFIER_SIMPLE_DEFORM -> {
                val mode = modifier.params[0].roundToInt().coerceIn(0, 3)
                val modeNames = listOf("Torção", "Afunilar", "Dobrar", "Esticar")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    modeNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 0, value.toFloat()) },
                            active = mode == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                val axis = modifier.params[1].roundToInt().coerceIn(0, 2)
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    for (a in 0..2) {
                        FlatButton(
                            text = AXIS_NAMES[a + 1],
                            onClick = { vm.setModifierParam(index, 1, a.toFloat()) },
                            active = axis == a,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                var factor by remember(modifier.params[2], mode) { mutableFloatStateOf(modifier.params[2]) }
                val range = if (mode == 0 || mode == 2) -720f..720f else -1f..1f
                LabeledSlider(
                    label = if (mode == 0 || mode == 2) "Ângulo" else "Fator",
                    value = factor.coerceIn(range.start, range.endInclusive),
                    valueRange = range,
                    display = { if (mode == 0 || mode == 2) formatDecimal(it, 0) + "°" else formatSigned(it, 2) },
                    onValueChange = { factor = it },
                    onCommit = { vm.setModifierParam(index, 2, factor) }
                )
            }
            MODIFIER_CAST -> {
                val shape = modifier.params[0].roundToInt().coerceIn(0, 2)
                val shapeNames = listOf("Esfera", "Cilindro", "Cubo")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    shapeNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 0, value.toFloat()) },
                            active = shape == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                ModifierParamSlider(
                    caption = "Intensidade",
                    value = modifier.params[1],
                    valueRange = 0f..1f,
                    onCommit = { vm.setModifierParam(index, 1, it) }
                )
                Spacer(Modifier.height(4.dp))
                val axis = modifier.params[2].roundToInt().coerceIn(0, 3)
                val axisNames = listOf("Todas", "X", "Y", "Z")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    axisNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 2, value.toFloat()) },
                            active = axis == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
            }
            MODIFIER_DISPLACE -> {
                ModifierParamSlider(
                    caption = "Força",
                    value = modifier.params[0],
                    valueRange = -0.5f..0.5f,
                    onCommit = { vm.setModifierParam(index, 0, it) }
                )
                Spacer(Modifier.height(4.dp))
                val direction = modifier.params[1].roundToInt().coerceIn(0, 3)
                val directionNames = listOf("Normal", "X", "Y", "Z")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    directionNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 1, value.toFloat()) },
                            active = direction == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                val coords = modifier.params[2].roundToInt().coerceIn(0, 2)
                val coordsNames = listOf("Objeto", "UV", "Global")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    coordsNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 2, value.toFloat()) },
                            active = coords == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                val texture = modifier.params[3].roundToInt().coerceIn(0, 2)
                val textureNames = listOf("Ruído", "Voronoi", "Imagem")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    textureNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 3, value.toFloat()) },
                            active = texture == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
            }
            MODIFIER_WELD -> {
                var distance by remember(modifier.params[0]) {
                    mutableFloatStateOf(modifier.params[0].coerceIn(0.001f, 0.2f))
                }
                LabeledSlider(
                    label = "Distância",
                    value = distance,
                    valueRange = 0.001f..0.2f,
                    display = { formatDecimal(it, 3) },
                    onValueChange = { distance = it },
                    onCommit = { vm.setModifierParam(index, 0, distance) }
                )
                Spacer(Modifier.height(4.dp))
                val weldMode = modifier.params[1].roundToInt().coerceIn(0, 1)
                val weldNames = listOf("Manter primeiro", "Centro do grupo")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    weldNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 1, value.toFloat()) },
                            active = weldMode == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
            }
            MODIFIER_SMOOTH -> {
                val iterations = modifier.params[0].roundToInt().coerceIn(0, 12)
                Row(verticalAlignment = Alignment.CenterVertically) {
                    FieldLabel("Repetições", Modifier.weight(1f))
                    Stepper(
                        valueText = iterations.toString(),
                        onMinus = { if (iterations > 0) vm.setModifierParam(index, 0, (iterations - 1).toFloat()) },
                        onPlus = { if (iterations < 12) vm.setModifierParam(index, 0, (iterations + 1).toFloat()) },
                        canMinus = iterations > 0,
                        canPlus = iterations < 12
                    )
                }
                Spacer(Modifier.height(4.dp))
                ModifierParamSlider(
                    caption = "Intensidade",
                    value = modifier.params[1],
                    valueRange = 0.1f..1f,
                    onCommit = { vm.setModifierParam(index, 1, it) }
                )
                Spacer(Modifier.height(4.dp))
                val smoothAxis = modifier.params[2].roundToInt().coerceIn(0, 3)
                val smoothAxisNames = listOf("Todas", "X", "Y", "Z")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    smoothAxisNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 2, value.toFloat()) },
                            active = smoothAxis == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
            }
            MODIFIER_SCREW -> {
                val axis = modifier.params[0].roundToInt().coerceIn(0, 2)
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    for (a in 0..2) {
                        FlatButton(
                            text = AXIS_NAMES[a + 1],
                            onClick = { vm.setModifierParam(index, 0, a.toFloat()) },
                            active = axis == a,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                val steps = modifier.params[1].roundToInt().coerceIn(3, 128)
                Row(verticalAlignment = Alignment.CenterVertically) {
                    FieldLabel("Passos", Modifier.weight(1f))
                    Stepper(
                        valueText = steps.toString(),
                        onMinus = { if (steps > 3) vm.setModifierParam(index, 1, (steps - 1).toFloat()) },
                        onPlus = { if (steps < 128) vm.setModifierParam(index, 1, (steps + 1).toFloat()) },
                        canMinus = steps > 3,
                        canPlus = steps < 128
                    )
                }
                Spacer(Modifier.height(4.dp))
                ModifierParamSlider(
                    caption = "Ângulo",
                    value = modifier.params[2],
                    valueRange = -720f..720f,
                    onCommit = { vm.setModifierParam(index, 2, it) }
                )
                ModifierParamSlider(
                    caption = "Passo do parafuso",
                    value = modifier.params[3],
                    valueRange = -1f..1f,
                    onCommit = { vm.setModifierParam(index, 3, it) }
                )
            }
            MODIFIER_WIREFRAME -> {
                ModifierParamSlider(
                    caption = "Espessura",
                    value = modifier.params[0],
                    valueRange = 0.001f..0.3f,
                    onCommit = { vm.setModifierParam(index, 0, it) }
                )
                Spacer(Modifier.height(4.dp))
                KzCheckbox(
                    checked = modifier.params[1] > 0.5f,
                    onCheckedChange = { vm.setModifierParam(index, 1, if (it) 1f else 0f) },
                    label = "Espessura relativa ao tamanho"
                )
            }
            MODIFIER_DECIMATE -> {
                val decimateMode = modifier.params[0].roundToInt().coerceIn(0, 1)
                val decimateNames = listOf("Colapso", "Planar")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    decimateNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 0, value.toFloat()) },
                            active = decimateMode == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                ModifierParamSlider(
                    caption = "Proporção de vértices",
                    value = modifier.params[1],
                    valueRange = 0.05f..1f,
                    onCommit = { vm.setModifierParam(index, 1, it) }
                )
                if (decimateMode == 1) {
                    Spacer(Modifier.height(4.dp))
                    ModifierParamSlider(
                        caption = "Ângulo limite",
                        value = modifier.params[2],
                        valueRange = 0f..90f,
                        onCommit = { vm.setModifierParam(index, 2, it) }
                    )
                }
                Spacer(Modifier.height(4.dp))
                var triLimit by remember(modifier.params[3]) { mutableFloatStateOf(modifier.params[3]) }
                LabeledSlider(
                    label = "Limite de triângulos (0 = sem limite)",
                    value = triLimit,
                    valueRange = 0f..200000f,
                    display = { formatDecimal(it, 0) },
                    onValueChange = { triLimit = it },
                    onCommit = { vm.setModifierParam(index, 3, triLimit) }
                )
            }
            MODIFIER_SHRINKWRAP -> {
                val wrapMode = modifier.params[0].roundToInt().coerceIn(0, 2)
                val wrapNames = listOf("Superfície", "Vértice", "Normal")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    wrapNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 0, value.toFloat()) },
                            active = wrapMode == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                ModifierParamSlider(
                    caption = "Deslocamento",
                    value = modifier.params[1],
                    valueRange = -0.5f..0.5f,
                    onCommit = { vm.setModifierParam(index, 1, it) }
                )
                Spacer(Modifier.height(4.dp))
                FieldLabel("Objeto alvo")
                Spacer(Modifier.height(3.dp))
                val wrapTargets = vm.scene.objects.withIndex().filter { it.index != vm.scene.active }
                if (wrapTargets.isEmpty()) {
                    Text(
                        text = "Adicione outro objeto para servir de alvo.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.Muted
                    )
                } else {
                    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                        wrapTargets.forEach { entry ->
                            FlatButton(
                                text = entry.value.name,
                                onClick = { vm.setModifierParam(index, 2, entry.index.toFloat()) },
                                active = modifier.params[2].roundToInt() == entry.index,
                                modifier = Modifier.fillMaxWidth(),
                                height = 22
                            )
                        }
                    }
                }
            }
            MODIFIER_LATTICE -> {
                FieldLabel("Objeto gaiola")
                Spacer(Modifier.height(3.dp))
                val latticeTargets = vm.scene.objects.withIndex().filter { it.index != vm.scene.active }
                if (latticeTargets.isEmpty()) {
                    Text(
                        text = "Crie uma grade e deforme os pontos para usar como gaiola.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.Muted
                    )
                } else {
                    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                        latticeTargets.forEach { entry ->
                            FlatButton(
                                text = entry.value.name,
                                onClick = { vm.setModifierParam(index, 0, entry.index.toFloat()) },
                                active = modifier.params[0].roundToInt() == entry.index,
                                modifier = Modifier.fillMaxWidth(),
                                height = 22
                            )
                        }
                    }
                }
            }
            MODIFIER_CURVE -> {
                val curveMode = modifier.params[0].roundToInt().coerceIn(0, 1)
                val curveNames = listOf("Dobrar", "Esticar")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    curveNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 0, value.toFloat()) },
                            active = curveMode == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                val curveAxis = modifier.params[3].roundToInt().coerceIn(0, 2)
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    for (a in 0..2) {
                        FlatButton(
                            text = "Eixo ${AXIS_NAMES[a + 1]}",
                            onClick = { vm.setModifierParam(index, 3, a.toFloat()) },
                            active = curveAxis == a,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                ModifierParamSlider(
                    caption = "Uso do caminho",
                    value = modifier.params[2],
                    valueRange = 0.1f..2f,
                    onCommit = { vm.setModifierParam(index, 2, it) }
                )
                Spacer(Modifier.height(4.dp))
                FieldLabel("Objeto caminho (usa a ordem dos vértices)")
                Spacer(Modifier.height(3.dp))
                val curveTargets = vm.scene.objects.withIndex().filter { it.index != vm.scene.active }
                Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                    curveTargets.forEach { entry ->
                        FlatButton(
                            text = entry.value.name,
                            onClick = { vm.setModifierParam(index, 1, entry.index.toFloat()) },
                            active = modifier.params[1].roundToInt() == entry.index,
                            modifier = Modifier.fillMaxWidth(),
                            height = 22
                        )
                    }
                }
            }
            MODIFIER_SKIN -> {
                ModifierParamSlider(
                    caption = "Raio",
                    value = modifier.params[0],
                    valueRange = 0.005f..0.5f,
                    onCommit = { vm.setModifierParam(index, 0, it) }
                )
                Spacer(Modifier.height(4.dp))
                val skinSmooth = modifier.params[1].roundToInt().coerceIn(0, 4)
                Row(verticalAlignment = Alignment.CenterVertically) {
                    FieldLabel("Suavizar", Modifier.weight(1f))
                    Stepper(
                        valueText = skinSmooth.toString(),
                        onMinus = { if (skinSmooth > 0) vm.setModifierParam(index, 1, (skinSmooth - 1).toFloat()) },
                        onPlus = { if (skinSmooth < 4) vm.setModifierParam(index, 1, (skinSmooth + 1).toFloat()) },
                        canMinus = skinSmooth > 0,
                        canPlus = skinSmooth < 4
                    )
                }
                Spacer(Modifier.height(4.dp))
                Text(
                    text = "Cria volume ao redor das arestas. Vértices isolados e pontas ganham tampas.",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted
                )
            }
            MODIFIER_MULTIRES -> {
                val level = modifier.params[0].roundToInt().coerceIn(1, 4)
                Row(verticalAlignment = Alignment.CenterVertically) {
                    FieldLabel("Nível", Modifier.weight(1f))
                    Stepper(
                        valueText = level.toString(),
                        onMinus = { if (level > 1) vm.setModifierParam(index, 0, (level - 1).toFloat()) },
                        onPlus = { if (level < 4) vm.setModifierParam(index, 0, (level + 1).toFloat()) },
                        canMinus = level > 1,
                        canPlus = level < 4
                    )
                }
                Spacer(Modifier.height(4.dp))
                Text(
                    text = "Subdivide para escultura. O detalhe é editado no modo Esculpir com multirresolução.",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted
                )
            }
            MODIFIER_REMESH -> {
                val remeshMode = modifier.params[0].roundToInt().coerceIn(0, 2)
                val remeshNames = listOf("Voxels", "Blocos", "Suavização")
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    remeshNames.forEachIndexed { value, name ->
                        FlatButton(
                            text = name,
                            onClick = { vm.setModifierParam(index, 0, value.toFloat()) },
                            active = remeshMode == value,
                            modifier = Modifier.weight(1f),
                            height = 22
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                var voxelSize by remember(modifier.params[1]) {
                    mutableFloatStateOf(modifier.params[1].coerceIn(0.01f, 0.5f))
                }
                LabeledSlider(
                    label = "Tamanho do voxel",
                    value = voxelSize,
                    valueRange = 0.01f..0.5f,
                    display = { formatDecimal(it, 2) },
                    onValueChange = { voxelSize = it },
                    onCommit = { vm.setModifierParam(index, 1, voxelSize) }
                )
                if (remeshMode == 2) {
                    Spacer(Modifier.height(4.dp))
                    val iterations = modifier.params[2].roundToInt().coerceIn(0, 10)
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        FieldLabel("Iterações de suavização", Modifier.weight(1f))
                        Stepper(
                            valueText = iterations.toString(),
                            onMinus = { if (iterations > 0) vm.setModifierParam(index, 2, (iterations - 1).toFloat()) },
                            onPlus = { if (iterations < 10) vm.setModifierParam(index, 2, (iterations + 1).toFloat()) },
                            canMinus = iterations > 0,
                            canPlus = iterations < 10
                        )
                    }
                }
                Spacer(Modifier.height(4.dp))
                Text(
                    text = "Recria a malha em voxels ou blocos. A suavização aplica iterações extras de relaxamento depois da remalhagem.",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted
                )
            }
        }
        Spacer(Modifier.height(5.dp))
        FlatButton(
            text = "Aplicar este modificador",
            onClick = { vm.applyModifier(index) },
            icon = KIconKind.Check,
            modifier = Modifier.fillMaxWidth(),
            height = 22
        )
    }
}

@Composable
private fun ModifierParamSlider(
    caption: String,
    value: Float,
    valueRange: ClosedFloatingPointRange<Float>,
    onCommit: (Float) -> Unit
) {
    var local by remember(value) { mutableFloatStateOf(value) }
    LabeledSlider(
        label = caption,
        value = local,
        valueRange = valueRange,
        display = { formatSigned(it, 2) },
        onValueChange = { local = it },
        onCommit = { onCommit(local) }
    )
}

@Composable
private fun SceneProperties(vm: EditorViewModel) {
    val cam = vm.scene.sceneCamera
    val activeObj = vm.scene.objects.getOrNull(vm.scene.active)
    Row(verticalAlignment = Alignment.CenterVertically) {
        FieldLabel("Coleções (${vm.scene.collections.size})", Modifier.weight(1f))
        FlatButton(text = "+ Coleção", onClick = { vm.addCollection() }, height = 22)
    }
    Spacer(Modifier.height(4.dp))
    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
        vm.scene.collections.forEachIndexed { index, collection ->
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(24.dp)
                    .clip(FlatShape)
                    .background(Kz.PanelHigh)
                    .padding(start = 4.dp, end = 2.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                IconButton(
                    kind = if (collection.visible) KIconKind.Eye else KIconKind.EyeOff,
                    onClick = { vm.setCollectionVisible(index, !collection.visible) },
                    boxSize = 20,
                    iconSize = 12,
                    tint = if (collection.visible) Kz.PaperDim else Kz.MutedDark,
                    label = "Visibilidade da coleção"
                )
                Spacer(Modifier.width(3.dp))
                Text(
                    text = collection.name,
                    style = MaterialTheme.typography.bodySmall,
                    color = if (collection.visible) Kz.Paper else Kz.MutedDark,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                FlatButton(
                    text = if (activeObj?.collection == index) "Ativo aqui" else "Mover ativo",
                    onClick = { vm.setActiveObjectCollection(index) },
                    active = activeObj?.collection == index,
                    enabled = activeObj != null,
                    height = 20
                )
            }
        }
    }
    Spacer(Modifier.height(8.dp))
    HDivider()
    Spacer(Modifier.height(8.dp))
    FieldLabel("Câmera da cena")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Usar vista atual",
            onClick = { vm.copyViewToSceneCamera() },
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Ir para câmera",
            onClick = { vm.useSceneCamera() },
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    Spacer(Modifier.height(4.dp))
    var fov by remember(cam.fov) { mutableFloatStateOf(cam.fov) }
    LabeledSlider(
        label = "Abertura (FOV)",
        value = fov,
        valueRange = 15f..110f,
        display = { "${it.roundToInt()}°" },
        onValueChange = { fov = it },
        onCommit = { vm.applySceneCamera(fov = fov, ortho = cam.ortho) }
    )
    var dist by remember(cam.distance) { mutableFloatStateOf(cam.distance) }
    LabeledSlider(
        label = "Distância",
        value = dist,
        valueRange = 0.5f..20f,
        display = { formatDecimal(it, 1) },
        onValueChange = { dist = it },
        onCommit = { vm.applySceneCamera(fov = cam.fov, ortho = cam.ortho, distance = dist) }
    )
    var yawDeg by remember(cam.yaw) { mutableFloatStateOf(Math.toDegrees(cam.yaw.toDouble()).toFloat()) }
    LabeledSlider(
        label = "Ângulo horizontal",
        value = yawDeg,
        valueRange = -180f..180f,
        display = { "${it.roundToInt()}°" },
        onValueChange = { yawDeg = it },
        onCommit = {
            vm.applySceneCamera(
                fov = cam.fov,
                ortho = cam.ortho,
                yaw = Math.toRadians(yawDeg.toDouble()).toFloat()
            )
        }
    )
    var pitchDeg by remember(cam.pitch) { mutableFloatStateOf(Math.toDegrees(cam.pitch.toDouble()).toFloat()) }
    LabeledSlider(
        label = "Ângulo vertical",
        value = pitchDeg,
        valueRange = -80f..80f,
        display = { "${it.roundToInt()}°" },
        onValueChange = { pitchDeg = it },
        onCommit = {
            vm.applySceneCamera(
                fov = cam.fov,
                ortho = cam.ortho,
                pitch = Math.toRadians(pitchDeg.toDouble()).toFloat()
            )
        }
    )
    KzCheckbox(
        checked = cam.ortho,
        onCheckedChange = { vm.applySceneCamera(fov = cam.fov, ortho = it) },
        label = "Câmera ortográfica"
    )
    Spacer(Modifier.height(8.dp))
    HDivider()
    Spacer(Modifier.height(8.dp))
    Row(verticalAlignment = Alignment.CenterVertically) {
        FieldLabel("Luzes (${vm.scene.lights.size})", Modifier.weight(1f))
        FlatButton(text = "Restaurar", onClick = { vm.resetLights() }, height = 22)
    }
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        LIGHT_TYPE_NAMES.forEachIndexed { type, name ->
            FlatButton(
                text = "+ $name",
                onClick = { vm.addLight(type) },
                modifier = Modifier.weight(1f),
                height = 24
            )
        }
    }
    Spacer(Modifier.height(5.dp))
    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
        vm.scene.lights.forEachIndexed { index, light ->
            val active = vm.scene.activeLight == index
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(24.dp)
                    .clip(FlatShape)
                    .background(if (active) Kz.Blue.copy(alpha = 0.62f) else Kz.PanelHigh)
                    .clickable { vm.selectLight(index) }
                    .padding(start = 4.dp, end = 1.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Box(
                    modifier = Modifier
                        .size(9.dp)
                        .background(Color(android.graphics.Color.parseColor(light.colorHex)), FlatShape)
                        .border(1.dp, Kz.Border, FlatShape)
                )
                Spacer(Modifier.width(5.dp))
                Text(
                    text = light.name,
                    style = MaterialTheme.typography.bodySmall,
                    color = if (light.visible) Kz.Paper else Kz.MutedDark,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                Text(
                    text = LIGHT_TYPE_NAMES.getOrElse(light.type) { "Luz" },
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted,
                    modifier = Modifier.padding(horizontal = 3.dp)
                )
                IconButton(
                    kind = if (light.visible) KIconKind.Eye else KIconKind.EyeOff,
                    onClick = { vm.toggleLightVisibility(index) },
                    boxSize = 20,
                    iconSize = 12,
                    tint = if (light.visible) Kz.PaperDim else Kz.MutedDark,
                    label = "Visibilidade da luz"
                )
                IconButton(
                    kind = KIconKind.Trash,
                    onClick = { vm.deleteLight(index) },
                    boxSize = 20,
                    iconSize = 11,
                    tint = Kz.Muted,
                    label = "Remover luz"
                )
            }
        }
    }
    val activeIndex = vm.scene.activeLight
    val activeLight = vm.scene.lights.getOrNull(activeIndex)
    if (activeLight != null) {
        Spacer(Modifier.height(8.dp))
        LightEditor(vm, activeIndex, activeLight)
    } else if (vm.scene.lights.isNotEmpty()) {
        Spacer(Modifier.height(5.dp))
        Text(
            text = "Toque em uma luz para editar tipo, cor, intensidade e posição.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted
        )
    }
    Spacer(Modifier.height(6.dp))
}

@Composable
private fun LightEditor(vm: EditorViewModel, index: Int, light: LightUi) {
    val maxIntensity = if (light.type == 1) 4f else 12f
    var intensity by remember(index, light.intensity, light.type) {
        mutableFloatStateOf(light.intensity.coerceIn(0f, maxIntensity))
    }
    var range by remember(index, light.range, light.type) {
        mutableFloatStateOf(light.range.coerceIn(0.5f, 30f))
    }
    var spot by remember(index, light.spot, light.type) {
        mutableFloatStateOf(light.spot.coerceIn(5f, 85f))
    }
    var areaX by remember(index, light.areaSizeX, light.type) { mutableFloatStateOf(light.areaSizeX) }
    var areaY by remember(index, light.areaSizeY, light.type) { mutableFloatStateOf(light.areaSizeY) }
    var pickerOpen by remember(index) { mutableStateOf(false) }
    var pickerOriginal by remember(index) { mutableStateOf(light.colorHex) }
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .background(Kz.PanelHigh, FlatShape)
            .padding(6.dp)
    ) {
        Text(
            text = light.name,
            style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
            color = Kz.Paper
        )
        Spacer(Modifier.height(4.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            LIGHT_TYPE_NAMES.forEachIndexed { type, name ->
                FlatButton(
                    text = name,
                    onClick = { vm.setLightType(index, type) },
                    active = light.type == type,
                    modifier = Modifier.weight(1f),
                    height = 22
                )
            }
        }
        if (light.type == 3) {
            Spacer(Modifier.height(4.dp))
            Text(
                text = "Tamanho da luz de \u00e1rea",
                style = MaterialTheme.typography.labelSmall,
                color = Kz.Muted
            )
            Spacer(Modifier.height(2.dp))
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                Text(
                    text = "Largura",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.PaperDim,
                    modifier = Modifier.width(40.dp)
                )
                Slider(
                    value = areaX,
                    onValueChange = { value -> areaX = value },
                    onValueChangeFinished = { vm.setLightAreaSize(index, areaX, areaY) },
                    valueRange = 0.1f..5f,
                    modifier = Modifier.weight(1f)
                )
                Text(
                    text = java.lang.String.format(java.util.Locale.US, "%.1f", areaX),
                    style = TextStyle(fontFamily = PlexMono, fontSize = 10.sp),
                    color = Kz.PaperDim,
                    modifier = Modifier.width(30.dp)
                )
            }
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                Text(
                    text = "Altura",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.PaperDim,
                    modifier = Modifier.width(40.dp)
                )
                Slider(
                    value = areaY,
                    onValueChange = { value -> areaY = value },
                    onValueChangeFinished = { vm.setLightAreaSize(index, areaX, areaY) },
                    valueRange = 0.1f..5f,
                    modifier = Modifier.weight(1f)
                )
                Text(
                    text = java.lang.String.format(java.util.Locale.US, "%.1f", areaY),
                    style = TextStyle(fontFamily = PlexMono, fontSize = 10.sp),
                    color = Kz.PaperDim,
                    modifier = Modifier.width(30.dp)
                )
            }
        }
        Spacer(Modifier.height(5.dp))
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .height(26.dp)
                .clip(FlatShape)
                .background(Kz.PanelHigh)
                .clickable {
                    pickerOriginal = light.colorHex
                    pickerOpen = true
                }
                .padding(horizontal = 5.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Box(
                modifier = Modifier
                    .size(16.dp)
                    .background(Color(android.graphics.Color.parseColor(light.colorHex)), FlatShape)
                    .border(1.dp, Kz.Border, FlatShape)
            )
            Spacer(Modifier.width(5.dp))
            Text(
                text = light.colorHex.uppercase(),
                style = TextStyle(
                    fontFamily = PlexMono,
                    fontWeight = FontWeight.Medium,
                    fontSize = 10.sp,
                    color = Kz.Paper
                ),
                maxLines = 1,
                modifier = Modifier.weight(1f)
            )
            Text(
                text = "Cor da luz",
                style = MaterialTheme.typography.labelSmall,
                color = Kz.Muted
            )
        }
        if (pickerOpen) {
            ColorPickerDialog(
                initialHex = pickerOriginal,
                recent = vm.recentColors,
                onPreview = { hex -> vm.setLightColor(index, hex) },
                onConfirm = { hex ->
                    vm.setLightColor(index, hex)
                    vm.addRecentColor(hex)
                    pickerOpen = false
                },
                onDismiss = {
                    vm.setLightColor(index, pickerOriginal)
                    pickerOpen = false
                }
            )
        }
        Spacer(Modifier.height(4.dp))
        LabeledSlider(
            label = "Intensidade",
            value = intensity,
            valueRange = 0f..maxIntensity,
            display = { formatDecimal(it, 2) },
            onValueChange = { intensity = it },
            onCommit = { vm.setLightParams(index, intensity, light.range, light.spot) }
        )
        if (light.type != 1) {
            LabeledSlider(
                label = "Alcance",
                value = range,
                valueRange = 0.5f..30f,
                display = { formatDecimal(it, 1) },
                onValueChange = { range = it },
                onCommit = { vm.setLightParams(index, intensity, range, light.spot) }
            )
        }
        if (light.type == 2) {
            LabeledSlider(
                label = "Abertura do facho",
                value = spot,
                valueRange = 5f..85f,
                display = { "${it.roundToInt()}°" },
                onValueChange = { spot = it },
                onCommit = { vm.setLightParams(index, intensity, light.range, spot) }
            )
        }
        if (light.type != 1) {
            Spacer(Modifier.height(5.dp))
            TransformRow(
                caption = "Posição",
                values = light.pos,
                onCommit = { axis, value ->
                    val next = light.pos.copyOf()
                    next[axis] = value
                    vm.setLightPosition(index, next)
                }
            )
        }
        if (light.type != 0) {
            Spacer(Modifier.height(5.dp))
            TransformRow(
                caption = if (light.type == 1) "Direção da luz" else "Direção do facho",
                values = light.dir,
                onCommit = { axis, value ->
                    val next = light.dir.copyOf()
                    next[axis] = value
                    vm.setLightDirection(index, next)
                }
            )
        }
    }
}

@Composable
private fun FileProperties(
    vm: EditorViewModel,
    onImport: () -> Unit,
    onAbout: () -> Unit,
    onHelp: () -> Unit,
    onManual: () -> Unit,
    onUpdates: () -> Unit,
    onExportPng: () -> Unit
) {
    var nameText by remember(vm.scene.name) { mutableStateOf(vm.scene.name) }
    var confirmNew by remember { mutableStateOf(false) }
    var deleteCandidate by remember { mutableStateOf<ProjectInfo?>(null) }
    var pendingOpen by remember { mutableStateOf<ProjectInfo?>(null) }

    FieldLabel("Nome do projeto")
    Spacer(Modifier.height(3.dp))
    Row(verticalAlignment = Alignment.CenterVertically) {
        KzTextField(
            value = nameText,
            onValueChange = { nameText = it.take(40) },
            modifier = Modifier.weight(1f)
        )
        if (nameText.trim() != vm.scene.name && nameText.isNotBlank()) {
            Spacer(Modifier.width(4.dp))
            IconButton(
                kind = KIconKind.Check,
                onClick = { vm.setDocumentName(nameText) },
                boxSize = 24,
                iconSize = 13,
                background = Kz.Blue,
                tint = Kz.Paper,
                label = "Aplicar nome"
            )
        }
    }
    Spacer(Modifier.height(6.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Salvar",
            onClick = {
                vm.setDocumentName(nameText)
                vm.saveProject(false)
            },
            primary = true,
            modifier = Modifier.weight(1f)
        )
        FlatButton(
            text = "Salvar como",
            onClick = {
                vm.setDocumentName(nameText)
                vm.saveProject(true)
            },
            modifier = Modifier.weight(1f)
        )
    }
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Novo projeto",
            onClick = { confirmNew = true },
            modifier = Modifier.weight(1f)
        )
        FlatButton(
            text = "Importar modelo",
            onClick = onImport,
            modifier = Modifier.weight(1f)
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Exportar modelo")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        listOf(
            EXPORT_OBJ to "OBJ",
            EXPORT_STL to "STL",
            EXPORT_GLB to "GLB"
        ).forEach { (format, label) ->
            FlatButton(
                text = label,
                onClick = { vm.exportModel(format) },
                modifier = Modifier.weight(1f),
                active = true
            )
        }
    }
    Spacer(Modifier.height(4.dp))
    FlatButton(
        text = "Exportar PNG...",
        onClick = onExportPng,
        icon = KIconKind.Frame,
        modifier = Modifier.fillMaxWidth(),
        height = 24
    )
    Spacer(Modifier.height(3.dp))
    Text(
        text = "Render limpo em alta resolução, sem interface, para Downloads/CaligoModeler.",
        style = MaterialTheme.typography.labelSmall,
        color = Kz.Muted
    )

    Spacer(Modifier.height(10.dp))
    FieldLabel("Projetos salvos (${vm.projects.size})")
    Spacer(Modifier.height(4.dp))
    if (vm.projects.isEmpty()) {
        Text(
            text = "Nenhum projeto salvo. Use Salvar para guardar no aparelho.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(vertical = 2.dp)
        )
    }
    val dateFormat = remember { SimpleDateFormat("dd/MM/yyyy HH:mm", Locale("pt", "BR")) }
    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
        vm.projects.forEach { info ->
            val isCurrent = vm.currentFile == info.fileName
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(if (isCurrent) Kz.PanelHigher else Kz.PanelHigh, FlatShape)
                    .clickable {
                        if (vm.dirty && !isCurrent) pendingOpen = info else vm.openProject(info)
                    }
                    .padding(start = 6.dp, end = 2.dp, top = 3.dp, bottom = 3.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = info.title,
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.Paper,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                    Text(
                        text = dateFormat.format(Date(info.modified)),
                        style = MaterialTheme.typography.labelSmall,
                        color = Kz.Muted
                    )
                }
                IconButton(
                    kind = KIconKind.Trash,
                    onClick = { deleteCandidate = info },
                    boxSize = 22,
                    iconSize = 12,
                    tint = Kz.Muted,
                    label = "Apagar projeto"
                )
            }
        }
    }

    Spacer(Modifier.height(10.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Guia rápido",
            onClick = onHelp,
            icon = KIconKind.Info,
            modifier = Modifier.weight(1f)
        )
        FlatButton(
            text = "Sobre",
            onClick = onAbout,
            icon = KIconKind.Info,
            modifier = Modifier.weight(1f)
        )
    }
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Manual completo",
            onClick = onManual,
            icon = KIconKind.Info,
            modifier = Modifier.weight(1f)
        )
        FlatButton(
            text = "Atualizações",
            onClick = onUpdates,
            icon = KIconKind.Frame,
            modifier = Modifier.weight(1f)
        )
    }
    Spacer(Modifier.height(6.dp))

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
    pendingOpen?.let { info ->
        KzAlert(
            title = "Abrir projeto",
            text = "O projeto atual tem alterações não salvas. Abrir \"${info.title}\" e descartar essas alterações?",
            confirmLabel = "Abrir",
            danger = true,
            onConfirm = {
                vm.openProject(info)
                pendingOpen = null
            },
            onDismiss = { pendingOpen = null }
        )
    }
    deleteCandidate?.let { info ->
        KzAlert(
            title = "Remover projeto",
            text = "Apagar \"${info.title}\" do aparelho? Essa ação não pode ser desfeita.",
            confirmLabel = "Remover",
            danger = true,
            onConfirm = {
                vm.deleteProject(info)
                deleteCandidate = null
            },
            onDismiss = { deleteCandidate = null }
        )
    }
}

// ---- Dialogs ---------------------------------------------------------------

@Composable
fun KzAlert(
    title: String,
    text: String,
    confirmLabel: String,
    onConfirm: () -> Unit,
    onDismiss: () -> Unit,
    danger: Boolean = false
) {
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
                    Text(title, style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                }
                HDivider()
                Text(
                    text = text,
                    style = MaterialTheme.typography.bodySmall,
                    color = Kz.PaperDim,
                    modifier = Modifier.padding(12.dp)
                )
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(start = 12.dp, end = 12.dp, bottom = 12.dp),
                    horizontalArrangement = Arrangement.End
                ) {
                    FlatButton(text = "Cancelar", onClick = onDismiss)
                    Spacer(Modifier.width(6.dp))
                    FlatButton(
                        text = confirmLabel,
                        onClick = onConfirm,
                        primary = !danger,
                        danger = danger
                    )
                }
            }
        }
    }
}

private data class AdjustField(
    val label: String,
    val index: Int,
    val range: ClosedFloatingPointRange<Float>,
    val decimals: Int = 2
)

private fun adjustFields(kind: String): List<AdjustField> = when (kind) {
    "extrude", "extrude_individual" -> listOf(AdjustField("Distância", 0, -2f..2f))
    "inset", "inset_region" -> listOf(AdjustField("Inserir", 0, 0.01f..0.45f))
    "inset_depth" -> listOf(
        AdjustField("Inserir", 0, 0.01f..0.45f),
        AdjustField("Profundidade", 1, -1f..1f)
    )
    "bevel" -> listOf(
        AdjustField("Largura", 0, 0.01f..0.3f, 3),
        AdjustField("Segmentos", 1, 1f..8f, 0),
        AdjustField("Perfil", 2, -1f..1f),
        AdjustField("Porcentagem", 3, 0f..50f, 1),
        AdjustField("Ângulo", 4, 0f..60f, 0)
    )
    "spin_axis" -> listOf(
        AdjustField("Ângulo", 1, -360f..360f, 0),
        AdjustField("Passos", 2, 1f..48f, 0)
    )
    "spin" -> listOf(
        AdjustField("Ângulo", 6, -360f..360f, 0),
        AdjustField("Passos", 7, 1f..48f, 0)
    )
    "extrude_along", "extrude_along_individual" -> listOf(
        AdjustField("Delta X", 0, -2f..2f),
        AdjustField("Delta Y", 1, -2f..2f),
        AdjustField("Delta Z", 2, -2f..2f),
        AdjustField("Normal", 3, -2f..2f)
    )
    "slide" -> listOf(AdjustField("Fator", 0, -1f..1f))
    "bridge_loops", "bridge_faces" -> listOf(AdjustField("Segmentos", 0, 1f..16f, 0))
    "vertex_transform" -> listOf(AdjustField("Fator", 2, -2f..2f))
    "rip" -> listOf(AdjustField("Fator", 3, -1f..1f))
    else -> emptyList()
}

@Composable
private fun AdjustSlider(field: AdjustField, value: Float, onCommit: (Float) -> Unit) {
    var local by remember(field.index, value) {
        mutableFloatStateOf(value.coerceIn(field.range.start, field.range.endInclusive))
    }
    LabeledSlider(
        label = field.label,
        value = local,
        valueRange = field.range,
        display = { formatDecimal(it, field.decimals) },
        onValueChange = { local = it },
        onCommit = { onCommit(local) }
    )
}

@Composable
private fun PrecisionProperties(vm: EditorViewModel, onOpenOp: (ValueOp) -> Unit) {
    val scene = vm.scene
    FieldLabel("Ajustar última operação")
    Spacer(Modifier.height(3.dp))
    if (scene.hasLastOp) {
        Text(
            text = scene.lastOpLabel.ifBlank { "Operação recente" },
            style = MaterialTheme.typography.bodySmall.copy(fontWeight = FontWeight.SemiBold),
            color = Kz.Paper
        )
        val fields = adjustFields(scene.lastOpKind)
        if (fields.isEmpty()) {
            Spacer(Modifier.height(3.dp))
            Text(
                text = "Esta operação não tem parâmetros numéricos para reajustar. Use Desfazer para voltar.",
                style = MaterialTheme.typography.labelSmall,
                color = Kz.Muted
            )
        } else {
            Spacer(Modifier.height(2.dp))
            for (field in fields) {
                val current = scene.lastOpParams.getOrElse(field.index) { field.range.start }
                AdjustSlider(field, current) { vm.adjustLastOperation(field.index, it) }
            }
            Text(
                text = "Cada ajuste refaz a operação a partir do estado anterior e cria um passo no desfazer.",
                style = MaterialTheme.typography.labelSmall,
                color = Kz.Muted
            )
        }
    } else {
        Text(
            text = "Nenhuma operação recente. Aplique extrusão, bisel, loop cut, girar perfil ou outra operação para ajustar o valor aqui.",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Cursor 3D")
    Spacer(Modifier.height(3.dp))
    val cursor = scene.cursor3D
    Text(
        text = "X ${formatDecimal(cursor.getOrElse(0) { 0f }, 2)}  Y ${formatDecimal(cursor.getOrElse(1) { 0f }, 2)}  Z ${formatDecimal(cursor.getOrElse(2) { 0f }, 2)}",
        style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
        color = Kz.PaperDim
    )
    Spacer(Modifier.height(4.dp))
    FlatButton(
        text = "Editar posição do cursor",
        onClick = { onOpenOp(ValueOp.CURSOR_3D) },
        modifier = Modifier.fillMaxWidth(),
        height = 24
    )
    Spacer(Modifier.height(4.dp))
    FlatButton(
        text = if (vm.cursorPickArmed) "Capturar cursor: toque no viewport" else "Capturar cursor no viewport",
        onClick = { vm.toggleCursorPick() },
        active = vm.cursorPickArmed,
        modifier = Modifier.fillMaxWidth(),
        height = 24
    )
    Spacer(Modifier.height(4.dp))
    FlatButton(
        text = "Usar cursor como pivô",
        onClick = { vm.setPivotMode(1) },
        active = scene.pivotMode == 1,
        modifier = Modifier.fillMaxWidth(),
        height = 24
    )

    Spacer(Modifier.height(10.dp))
    FieldLabel("Pivô de transformação")
    Spacer(Modifier.height(4.dp))
    val pivots = listOf(
        0 to if (vm.scene.mode == MODE_OBJECT) "Centro" else "Mediana",
        1 to "Cursor 3D",
        3 to "Ativo",
        4 to "Caixa",
        5 to "Origem"
    )
    for (row in 0 until 3) {
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            for (col in 0..1) {
                val entry = pivots.getOrNull(row * 2 + col)
                if (entry != null) {
                    FlatButton(
                        text = entry.second,
                        onClick = { vm.setPivotMode(entry.first) },
                        active = scene.pivotMode == entry.first,
                        modifier = Modifier.weight(1f),
                        height = 24
                    )
                } else {
                    Spacer(Modifier.weight(1f))
                }
            }
        }
        if (row < 2) Spacer(Modifier.height(4.dp))
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Snap magnético")
    Spacer(Modifier.height(4.dp))
    val bits = listOf(1, 2, 4, 8, 16, 32)
    for (row in 0 until 3) {
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            for (col in 0..1) {
                val idx = row * 2 + col
                val bit = bits[idx]
                FlatButton(
                    text = SNAP_TARGET_NAMES[idx],
                    onClick = { vm.toggleSnapTarget(bit) },
                    active = (scene.snapTargets and bit) != 0,
                    modifier = Modifier.weight(1f),
                    height = 24
                )
            }
        }
        if (row < 2) Spacer(Modifier.height(4.dp))
    }
    Spacer(Modifier.height(4.dp))
    var increment by remember(scene.snapIncrement) { mutableFloatStateOf(scene.snapIncrement) }
    LabeledSlider(
        label = "Incremento",
        value = increment,
        valueRange = 0.05f..2f,
        display = { formatDecimal(it, 2) },
        onValueChange = { increment = it },
        onCommit = { vm.setSnapIncrement(increment) }
    )
    Spacer(Modifier.height(4.dp))
    var rotation by remember(scene.snapRotation) { mutableFloatStateOf(scene.snapRotation) }
    LabeledSlider(
        label = "Rotação",
        value = rotation,
        valueRange = 1f..90f,
        display = { "${it.roundToInt()}°" },
        onValueChange = { rotation = it },
        onCommit = { vm.setSnapRotation(rotation) }
    )

    Spacer(Modifier.height(10.dp))
    FieldLabel("Trava de eixo")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        for (axisIndex in 0..3) {
            FlatButton(
                text = AXIS_NAMES[axisIndex],
                onClick = { vm.setAxisLock(axisIndex) },
                active = scene.axisLock == axisIndex,
                modifier = Modifier.weight(1f),
                height = 24
            )
        }
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Espelho de transformação")
    Spacer(Modifier.height(4.dp))
    val mirrorNames = listOf("Off", "X", "Y", "Z")
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        for (axisIndex in 0..3) {
            FlatButton(
                text = mirrorNames[axisIndex],
                onClick = { vm.setMirrorAxis(axisIndex) },
                active = scene.mirrorAxis == axisIndex,
                modifier = Modifier.weight(1f),
                height = 24
            )
        }
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Bisect")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Preencher",
            onClick = { vm.toggleBisectFill() },
            active = vm.bisectFill,
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Manter: " + listOf("Ambos", "Positivo", "Negativo")[vm.bisectKeepSide.coerceIn(0, 2)],
            onClick = { vm.cycleBisectKeepSide() },
            active = vm.bisectKeepSide != 0,
            modifier = Modifier.weight(1f),
            height = 24
        )
    }

    Spacer(Modifier.height(10.dp))
    FieldLabel("Faca e Knife Project")
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = if (vm.knifeArmed) "Desarmar faca" else "Ativar faca",
            onClick = { vm.toggleKnife() },
            active = vm.knifeArmed,
            modifier = Modifier.weight(1f),
            height = 24
        )
        FlatButton(
            text = "Knife Project",
            onClick = { onOpenOp(ValueOp.KNIFE_PROJECT) },
            modifier = Modifier.weight(1f),
            height = 24
        )
    }
    if (scene.knifeActive) {
        Spacer(Modifier.height(4.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            FlatButton(
                text = "Concluir corte",
                onClick = { vm.finishKnife() },
                active = true,
                modifier = Modifier.weight(1f),
                height = 24
            )
            FlatButton(
                text = "Cancelar",
                onClick = { vm.cancelKnife() },
                modifier = Modifier.weight(1f),
                height = 24
            )
        }
    }
}

@Composable
fun ValueParamDialog(
    title: String,
    description: String,
    label: String,
    initial: Float,
    range: ClosedFloatingPointRange<Float>,
    confirmLabel: String = "Aplicar",
    decimals: Int = 2,
    onConfirm: (Float) -> Unit,
    onDismiss: () -> Unit
) {
    var value by remember { mutableFloatStateOf(initial.coerceIn(range.start, range.endInclusive)) }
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
                    Text(title, style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                }
                HDivider()
                Column(modifier = Modifier.padding(12.dp)) {
                    Text(description, style = MaterialTheme.typography.bodySmall, color = Kz.Muted)
                    Spacer(Modifier.height(10.dp))
                    Row(verticalAlignment = Alignment.Bottom) {
                        Box(
                            modifier = Modifier
                                .weight(1f)
                                .background(Kz.Input, FlatShape)
                                .padding(horizontal = 8.dp, vertical = 5.dp)
                        ) {
                            Text(
                                text = formatDecimal(value, decimals),
                                style = MaterialTheme.typography.bodyLarge.copy(
                                    fontFamily = PlexMono,
                                    fontWeight = FontWeight.SemiBold,
                                    fontSize = 18.sp
                                ),
                                color = Kz.Paper
                            )
                        }
                        Spacer(Modifier.width(8.dp))
                        Text(
                            text = label,
                            style = MaterialTheme.typography.labelSmall,
                            color = Kz.Muted,
                            modifier = Modifier.padding(bottom = 6.dp)
                        )
                    }
                    Spacer(Modifier.height(8.dp))
                    KzSlider(
                        value = value,
                        valueRange = range,
                        onValueChange = { value = it },
                        onValueChangeFinished = {},
                        modifier = Modifier.fillMaxWidth()
                    )
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween
                    ) {
                        Text(formatDecimal(range.start, 2), style = MaterialTheme.typography.labelSmall, color = Kz.Muted)
                        Text(formatDecimal(range.endInclusive, 2), style = MaterialTheme.typography.labelSmall, color = Kz.Muted)
                    }
                    Spacer(Modifier.height(10.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.End
                    ) {
                        FlatButton(text = "Cancelar", onClick = onDismiss)
                        Spacer(Modifier.width(6.dp))
                        FlatButton(text = confirmLabel, onClick = { onConfirm(value) }, primary = true)
                    }
                }
            }
        }
    }
}

@Composable
fun KeypadDialog(
    title: String,
    subtitle: String,
    allowNegative: Boolean = true,
    allowDecimal: Boolean = true,
    range: ClosedFloatingPointRange<Float>? = null,
    confirmLabel: String = "Aplicar",
    onConfirm: (Float) -> Unit,
    onDismiss: () -> Unit
) {
    var buffer by remember { mutableStateOf("0") }
    fun press(key: String) {
        when (key) {
            "C" -> buffer = "0"
            "DEL" -> buffer = if (buffer.length <= 1 || (buffer.length == 2 && buffer.startsWith("-"))) "0" else buffer.dropLast(1)
            "+/-" -> {
                if (!allowNegative) return
                buffer = when {
                    buffer.startsWith("-") -> buffer.removePrefix("-")
                    buffer == "0" || buffer == "0." -> buffer
                    else -> "-$buffer"
                }
            }
            "." -> {
                if (allowDecimal && !buffer.contains('.')) {
                    buffer = if (buffer == "0") "0." else "$buffer."
                }
            }
            else -> {
                buffer = when {
                    buffer == "0" -> key
                    buffer == "-0" -> "-$key"
                    buffer.replace("-", "").replace(".", "").length >= 8 -> buffer
                    else -> buffer + key
                }
            }
        }
    }
    val parsed = buffer.toFloatOrNull()
    val valid = parsed != null &&
        (allowNegative || parsed >= 0f) &&
        (range == null || (parsed >= range.start && parsed <= range.endInclusive))

    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier.width(280.dp)
        ) {
            Column {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.InkLift)
                        .padding(horizontal = 12.dp, vertical = 8.dp)
                ) {
                    Column {
                        Text(title, style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                        Text(subtitle, style = MaterialTheme.typography.labelSmall, color = Kz.Muted)
                    }
                }
                HDivider()
                Column(modifier = Modifier.padding(10.dp)) {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(Kz.Input, FlatShape)
                            .padding(horizontal = 8.dp, vertical = 6.dp)
                    ) {
                        Text(
                            text = buffer,
                            style = MaterialTheme.typography.bodyLarge.copy(
                                fontFamily = PlexMono,
                                fontWeight = FontWeight.SemiBold,
                                fontSize = 20.sp
                            ),
                            color = if (valid) Kz.Paper else Kz.Danger,
                            maxLines = 1
                        )
                    }
                    if (range != null) {
                        Spacer(Modifier.height(3.dp))
                        Text(
                            text = "Intervalo: ${formatDecimal(range.start, 2)} a ${formatDecimal(range.endInclusive, 2)}",
                            style = MaterialTheme.typography.labelSmall,
                            color = Kz.Muted
                        )
                    }
                    Spacer(Modifier.height(8.dp))
                    val rows = listOf(
                        listOf("7", "8", "9", "C"),
                        listOf("4", "5", "6", "DEL"),
                        listOf("1", "2", "3", ".")
                    )
                    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        rows.forEach { row ->
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.spacedBy(4.dp)
                            ) {
                                row.forEach { key ->
                                    KeypadKey(
                                        label = key,
                                        modifier = Modifier.weight(1f),
                                        enabled = when (key) {
                                            "." -> allowDecimal
                                            "DEL" -> buffer != "0"
                                            else -> true
                                        }
                                    ) { press(key) }
                                }
                            }
                        }
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(4.dp)
                        ) {
                            KeypadKey(label = "0", modifier = Modifier.weight(2f)) { press("0") }
                            KeypadKey(
                                label = "+/-",
                                modifier = Modifier.weight(2f),
                                enabled = allowNegative
                            ) { press("+/-") }
                        }
                    }
                    if (!valid) {
                        Spacer(Modifier.height(6.dp))
                        Text(
                            text = when {
                                parsed == null -> "Digite um número válido."
                                !allowNegative && parsed < 0f -> "Use um valor maior que zero."
                                else -> "Valor fora do intervalo permitido."
                            },
                            style = MaterialTheme.typography.labelSmall,
                            color = Kz.Danger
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
                            text = confirmLabel,
                            onClick = { if (valid && parsed != null) onConfirm(parsed) },
                            enabled = valid,
                            primary = true
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun KeypadKey(
    label: String,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    onClick: () -> Unit
) {
    val isSymbol = label == "C" || label == "DEL" || label == "+/-" || label == "."
    Box(
        modifier = modifier
            .height(40.dp)
            .clip(FlatShape)
            .background(if (enabled) Kz.PanelHigh else Kz.Panel)
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = label,
            style = if (isSymbol) {
                MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold)
            } else {
                MaterialTheme.typography.bodyLarge.copy(
                    fontFamily = PlexMono,
                    fontWeight = FontWeight.Medium,
                    fontSize = 15.sp
                )
            },
            color = when {
                !enabled -> Kz.MutedDark
                label == "C" || label == "DEL" -> Kz.Ember
                else -> Kz.Paper
            },
            textAlign = TextAlign.Center
        )
    }
}

@Composable
private fun HelpBlock(title: String, lines: List<String>) {
    Text(
        text = title,
        style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
        color = Kz.Ember
    )
    Spacer(Modifier.height(3.dp))
    for (line in lines) {
        Row(
            modifier = Modifier.padding(bottom = 2.dp),
            verticalAlignment = Alignment.Top
        ) {
            Text(
                text = "\u2022",
                style = MaterialTheme.typography.bodySmall,
                color = Kz.Muted,
                modifier = Modifier.width(10.dp)
            )
            Text(
                text = line,
                style = MaterialTheme.typography.bodySmall,
                color = Kz.PaperDim,
                modifier = Modifier.weight(1f)
            )
        }
    }
    Spacer(Modifier.height(9.dp))
}

@Composable
fun HelpDialog(onDismiss: () -> Unit) {
    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier.width(460.dp)
        ) {
            Column {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.InkLift)
                        .padding(horizontal = 12.dp, vertical = 8.dp)
                ) {
                    Text("Guia rápido", style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                }
                HDivider()
                Column(
                    modifier = Modifier
                        .padding(14.dp)
                        .heightIn(max = 360.dp)
                        .verticalScroll(rememberScrollState())
                ) {
                    HelpBlock(
                        "Primeiros passos",
                        listOf(
                            "A cena começa com um cubo. Gire e aproxime a vista até enxergar bem o objeto antes de editar.",
                            "Escolha o modo de edição acima do viewport: Objeto move a peça inteira; Vértice, Aresta e Face editam a malha.",
                            "Para começar simples, selecione uma face e use Malha > Extrudar. Cada operação pode ser desfeita em Editar > Desfazer.",
                            "Salve o projeto em Arquivo > Salvar. O trabalho também é gravado automaticamente e recuperado se o aplicativo fechar."
                        )
                    )
                    HelpBlock(
                        "Navegar na cena",
                        listOf(
                            "Arraste com um dedo fora do gizmo para orbitar a câmera.",
                            "Use dois dedos para deslocar e pinçar para aproximar ou afastar.",
                            "Com mouse ou caneta: rode a roda para zoom, arraste com o botão direito para orbitar e com o botão do meio para deslocar.",
                            "No canto superior direito, os botões redondos controlam zoom, enquadramento e a troca entre perspectiva e ortográfica.",
                            "No gizmo de eixos, toque em uma bolinha X, Y ou Z para ver a cena de frente, de lado, de cima ou de baixo; arraste no gizmo para orbitar."
                        )
                    )
                    HelpBlock(
                        "Selecionar",
                        listOf(
                            "Escolha o modo Objeto, Vértice, Aresta ou Face no seletor acima do viewport.",
                            "Com a ferramenta Selecionar, toque em um elemento para selecioná-lo.",
                            "Ative Caixa para arrastar um retângulo de seleção.",
                            "O botão Substituir/Somar/Subtrair define se cada toque troca, adiciona ou remove da seleção.",
                            "No menu Editar ficam Selecionar tudo, Limpar, Inverter, encadeado, expandir, encolher, loop e anel de arestas."
                        )
                    )
                    HelpBlock(
                        "Transformar",
                        listOf(
                            "Escolha Mover, Girar ou Escalar na coluna à esquerda.",
                            "Arraste uma alça colorida do gizmo para trabalhar em um eixo só.",
                            "O cubo branco no centro do Escalar aumenta ou reduz tudo proporcionalmente, em todos os eixos.",
                            "O círculo central do Mover desloca no plano da tela e o anel externo do Girar gira livre.",
                            "Snap arredonda o arraste para grade de 0,25, giro de 15 graus e escala de 0,1. O valor atual aparece no centro inferior do viewport.",
                            "Valor abre a entrada numérica exata. No painel Objeto, os campos de Posição, Rotação e Escala também podem ser digitados.",
                            "Na aba Precisão ficam o Cursor 3D, os pivôs, o snap magnético por vértice, aresta, face, meio, incremento e rotação, a trava de eixo e o espelho de transformação. A mesma aba ajusta os parâmetros da última operação."
                        )
                    )
                    HelpBlock(
                        "Modelar",
                        listOf(
                            "O menu Adicionar cria cubo, esfera, cilindro, cone, toro e plano.",
                            "O menu Malha reúne extrusão, inserção com profundidade, bisel com perfil, porcentagem e ângulo limite, girar perfil em eixo padrão ou personalizado, ponte entre faces e loops, Grid Fill, faca interativa, Knife Project, cortar com linha ou por plano com preenchimento e escolha de lado, loop cut com vários cortes e deslize, deslizar aresta ou vértice, transformar vértices, rasgar, dividir, soldar, fundir, remover degeneradas, subdividir, mesclar, dissolver, suavizar, solidificar, preencher buracos, separar seleção, simetrizar, inverter e recalcular normais.",
                            "A Faca marca pontos sobre a malha com snap magnético e tem Concluir e Cancelar no topo do viewport; dois dedos continuam girando e movendo a câmera. O menu Editar traz seleções por similaridade, contorno, não manifold, por lados e caminho mais curto.",
                            "Com Prop. ativo no modo Selecionar, Mover, Girar e Escalar puxam os vértices vizinhos com queda suave; o botão R ajusta o raio.",
                            "O menu Objeto adiciona modificadores (Espelho com opção de cortar no plano, Array, Subdivisão, Solidificar, Triangular, Bisel com largura e segmentos e Booleano de união, diferença ou interseção com outro objeto). No painel Modificadores, as setas reordenam, o quadrado ativa ou desativa e Aplicar todos grava o resultado na malha.",
                            "Na lista Cena do painel, toque e segure um objeto para abrir as ações de duplicar, ocultar, aplicar modificadores e apagar."
                        )
                    )
                    HelpBlock(
                        "Luzes e câmera",
                        listOf(
                            "Na aba Cena do painel de propriedades ficam a câmera da cena e as luzes.",
                            "Usar vista atual salva o ângulo em que você está como câmera da cena; Ir para câmera volta para esse enquadramento. Ajuste abertura, distância e ângulos pelos controles.",
                            "Adicione luz de ponto, luz do sol ou spotlight. Cada luz tem cor, intensidade e, conforme o tipo, alcance, abertura do facho, posição e direção.",
                            "As luzes e a câmera aparecem como marcadores no viewport. Ocultar uma luz no painel desliga a iluminação dela."
                        )
                    )
                    HelpBlock(
                        "Arquivos e segurança",
                        listOf(
                            "Arquivo > Salvar guarda o projeto no aparelho e ele aparece na aba Arquivo do painel.",
                            "Importar modelo aceita OBJ, STL, GLB e GLTF (com buffers embutidos). O modelo é centralizado, apoiado na grade e ajustado para cerca de 2 unidades.",
                            "A importação roda em segundo plano com aviso de progresso, sem limite artificial de vértices, triângulos ou faces. O limite é a memória disponível no aparelho; se a operação passar do orçamento, o aplicativo explica o motivo e mantém a cena atual sem fechar.",
                            "Exportar OBJ, STL ou GLB grava o arquivo em Downloads/CaligoModeler preservando cores e materiais no GLB.",
                            "Exportar PNG renderiza a cena sem grade, gizmo, marcadores ou contornos de seleção, com fundo escuro ou transparente, e grava em Downloads/CaligoModeler.",
                            "O menu Editar mostra os últimos passos do histórico para voltar ou avançar vários de uma vez.",
                            "Alterações não salvas são gravadas automaticamente. Se o aplicativo fechar, a sessão é recuperada na próxima abertura.",
                            "Em cenas muito pesadas o autosave automático é pausado para não travar o aparelho; salve o projeto manualmente em Arquivo > Salvar. Autosaves enormes ou corrompidos são descartados na abertura."
                        )
                    )
                    HelpBlock(
                        "Problemas comuns",
                        listOf(
                            "O modelo importado parece grande demais: use Visualizar > Enquadrar tudo ou o botão de enquadramento no canto do viewport. A importação já reduz o arquivo para cerca de 2 unidades.",
                            "O gizmo não aparece: ele só fica ativo nas ferramentas Mover, Girar e Escalar, com um objeto visível selecionado.",
                            "A operação não faz nada: confira o modo ativo e se há elementos selecionados. Bisel, Loop cut e Girar perfil precisam de arestas ou faces selecionadas.",
                            "Um modificador Booleano ficou sem efeito: escolha o objeto alvo no painel Modificadores. Se o alvo for apagado, o modificador é desligado.",
                            "Uma luz não ilumina: verifique se ela está visível na aba Cena e se a intensidade não está em zero.",
                            "Para recomeçar do zero: Arquivo > Novo projeto. O projeto atual pode ser salvo antes."
                        )
                    )
                    Text(
                        text = "Para o passo a passo completo, com tutorial e todos os comandos, abra Ajuda > Manual completo.",
                        style = MaterialTheme.typography.labelSmall,
                        color = Kz.Ember
                    )
                }
                HDivider()
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(10.dp),
                    horizontalArrangement = Arrangement.End
                ) {
                    FlatButton(text = "Fechar", onClick = onDismiss)
                }
            }
        }
    }
}

@Composable
fun AboutDialog(onDismiss: () -> Unit, onUpdates: (() -> Unit)? = null) {
    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier.width(420.dp)
        ) {
            Column {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.InkLift)
                        .padding(horizontal = 12.dp, vertical = 8.dp)
                ) {
                    Text("Sobre o Caligo Modeler", style = MaterialTheme.typography.titleSmall, color = Kz.Paper)
                }
                HDivider()
                Column(
                    modifier = Modifier
                        .padding(14.dp)
                        .heightIn(max = 240.dp)
                        .verticalScroll(rememberScrollState())
                ) {
                    Text(
                        text = "Caligo Modeler ${BuildConfig.VERSION_NAME}",
                        style = MaterialTheme.typography.titleMedium,
                        color = Kz.Paper
                    )
                    Spacer(Modifier.height(2.dp))
                    Text(
                        text = "Kizuri Studio",
                        style = MaterialTheme.typography.labelSmall,
                        color = Kz.Ember
                    )
                    Spacer(Modifier.height(10.dp))
                    Text(
                        text = "Modelador 3D poligonal para Android, em modo paisagem. Núcleo de malha em C++ com renderização OpenGL ES 3.2, edição por objeto, vértice, aresta e face, extrusão, bisel com segmentos, girar perfil, corte por linha, loop cut, modificadores não destrutivos incluindo Booleano, luzes e câmera de cena, importação OBJ, STL, GLB e GLTF, exportação de modelos e render PNG limpo em alta resolução, manual completo integrado e atualizações pelo próprio aplicativo.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.PaperDim
                    )
                    Spacer(Modifier.height(10.dp))
                    Text(
                        text = "Fontes: Bricolage Grotesque e IBM Plex Mono, sob SIL Open Font License 1.1. Os textos completos das licenças acompanham o aplicativo.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.PaperDim
                    )
                    Spacer(Modifier.height(10.dp))
                    Text(
                        text = "Software proprietário da Kizuri Studio. Site: kizuri-studio.me. O aplicativo não coleta dados pessoais e funciona sem conexão; a verificação de atualizações acessa apenas o canal oficial de releases da Kizuri Studio.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.PaperDim
                    )
                }
                HDivider()
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(10.dp),
                    horizontalArrangement = Arrangement.End
                ) {
                    if (onUpdates != null) {
                        FlatButton(text = "Verificar atualizações", onClick = onUpdates, icon = KIconKind.Frame)
                        Spacer(Modifier.width(6.dp))
                    }
                    FlatButton(text = "Fechar", onClick = onDismiss)
                }
            }
        }
    }
}
