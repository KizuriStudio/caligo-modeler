package me.kizuristudio.caligomodeler

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

private val NODE_TYPE_NAMES = listOf(
    "Saída", "Principled", "Imagem", "UV Map", "Mapeamento",
    "Mistura de cor", "Rampa de cor", "Matemática", "Bump", "Normal Map"
)

private val NODE_OUTPUTS = listOf(
    emptyList(),
    listOf("BSDF"),
    listOf("Cor", "Alfa"),
    listOf("Vetor"),
    listOf("Vetor"),
    listOf("Cor"),
    listOf("Cor"),
    listOf("Valor"),
    listOf("Normal"),
    listOf("Normal")
)

private val NODE_INPUTS = listOf(
    listOf("Superfície"),
    listOf("Cor base", "Metálico", "Rugosidade", "Cor emissiva", "Força emissiva", "Alfa", "Normal", "Oclusão"),
    listOf("Vetor"),
    emptyList(),
    listOf("Vetor"),
    listOf("Fac", "A", "B"),
    listOf("Fac", "Cor"),
    listOf("A", "B"),
    listOf("Altura", "Força"),
    listOf("Cor", "Força")
)

private val MAP_MODE_NAMES = listOf("UV", "Caixa", "Esfera", "Cilindro", "Objeto")

private val MIX_MODE_NAMES = listOf(
    "Misturar", "Multiplicar", "Adicionar", "Tela", "Sobrepor",
    "Escurecer", "Clarear", "Diferença", "Subtrair"
)

private val MATH_OP_NAMES = listOf(
    "Somar", "Subtrair", "Multiplicar", "Dividir", "Potência", "Mínimo", "Máximo",
    "Absoluto", "Piso", "Fração", "Seno", "Limitar", "Menor que", "Maior que",
    "Suave", "Degrau", "Raiz"
)

private val PROCEDURAL_NAMES = listOf("Ruído", "Voronoi", "Onda", "Tabuleiro", "Gradiente", "Musgrave", "Fractal")

private fun nodeTitle(node: MaterialNodeUi): String = "${node.id}: ${NODE_TYPE_NAMES.getOrElse(node.type) { "Nó" }}"

private fun cycleImage(current: Int, images: List<ImageUi>, forward: Boolean): Int {
    val count = images.size + 1
    if (count <= 1) return -1
    val position = (current + 1).coerceIn(0, count - 1)
    val next = if (forward) (position + 1) % count else (position - 1 + count) % count
    return next - 1
}

@Composable
private fun NodeSlider(
    label: String,
    value: Float,
    valueRange: ClosedFloatingPointRange<Float>,
    display: (Float) -> String = { formatDecimal(it, 2) },
    onCommit: (Float) -> Unit
) {
    val clamped = value.coerceIn(valueRange.start, valueRange.endInclusive)
    var current by remember(value) { mutableFloatStateOf(clamped) }
    LabeledSlider(
        label = label,
        value = current,
        valueRange = valueRange,
        display = display,
        onValueChange = { current = it },
        onCommit = { onCommit(current) }
    )
}

@Composable
private fun ArrowButton(text: String, enabled: Boolean = true, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .size(22.dp)
            .clip(FlatShape)
            .background(if (enabled) Kz.PanelHigh else Kz.Panel)
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
            color = if (enabled) Kz.PaperDim else Kz.MutedDark,
            maxLines = 1
        )
    }
}

@Composable
private fun StepperRow(
    label: String,
    value: String,
    onPrev: () -> Unit,
    onNext: () -> Unit,
    clearEnabled: Boolean = true,
    onClear: (() -> Unit)? = null
) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(3.dp)
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            maxLines = 1,
            modifier = Modifier.width(46.dp)
        )
        ArrowButton(text = "‹", onClick = onPrev)
        Text(
            text = value,
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Paper,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f)
        )
        ArrowButton(text = "›", onClick = onNext)
        if (onClear != null) {
            ArrowButton(text = "×", enabled = clearEnabled, onClick = onClear)
        }
    }
}

@Composable
private fun NodeColorRow(
    label: String,
    current: FloatArray,
    colors: List<String>,
    onPick: (FloatArray) -> Unit
) {
    val r = if (current.size > 0) current[0] else 0f
    val g = if (current.size > 1) current[1] else 0f
    val b = if (current.size > 2) current[2] else 0f
    val currentHex = rgbToHex(r, g, b)
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted,
            maxLines = 1,
            modifier = Modifier.width(52.dp)
        )
        colors.take(6).forEach { hex ->
            ColorSwatch(
                hex = hex,
                selected = currentHex.equals(hex, true),
                onClick = {
                    val rgb = hexToRgb(hex)
                    onPick(floatArrayOf(rgb[0], rgb[1], rgb[2]))
                },
                size = 16
            )
        }
    }
}

@Composable
private fun ImagePickerRow(
    label: String,
    current: Int,
    images: List<ImageUi>,
    onSelect: (Int) -> Unit
) {
    val selected = images.getOrNull(current)
    val name = selected?.name ?: "Nenhuma"
    val dimensions = if (selected != null && selected.width > 0 && selected.height > 0) {
        " ${selected.width}x${selected.height}"
    } else {
        ""
    }
    StepperRow(
        label = label,
        value = name + dimensions,
        onPrev = { onSelect(cycleImage(current, images, false)) },
        onNext = { onSelect(cycleImage(current, images, true)) },
        clearEnabled = current >= 0,
        onClear = { onSelect(-1) }
    )
}

@Composable
private fun MapModeButtons(current: Int, onSelect: (Int) -> Unit) {
    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
        Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) {
            for (mode in 0..2) {
                FlatButton(
                    text = MAP_MODE_NAMES[mode],
                    onClick = { onSelect(mode) },
                    active = current == mode,
                    modifier = Modifier.weight(1f),
                    height = 20
                )
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) {
            for (mode in 3..4) {
                FlatButton(
                    text = MAP_MODE_NAMES[mode],
                    onClick = { onSelect(mode) },
                    active = current == mode,
                    modifier = Modifier.weight(1f),
                    height = 20
                )
            }
        }
    }
}

@Composable
private fun AddNodeMenu(vm: EditorViewModel) {
    var open by remember { mutableStateOf(false) }
    Box {
        FlatButton(
            text = "Adicionar nó",
            onClick = { open = true },
            modifier = Modifier.fillMaxWidth(),
            height = 22,
            icon = KIconKind.Plus
        )
        DropdownMenu(
            expanded = open,
            onDismissRequest = { open = false },
            modifier = Modifier.background(Kz.Panel)
        ) {
            NODE_TYPE_NAMES.forEachIndexed { type, name ->
                if (type == 0) return@forEachIndexed
                DropdownMenuItem(
                    text = {
                        Text(
                            text = name,
                            style = MaterialTheme.typography.labelMedium,
                            color = Kz.Paper
                        )
                    },
                    onClick = {
                        open = false
                        vm.addMaterialNode(type)
                    }
                )
            }
        }
    }
}

@Composable
private fun MaterialNodeCard(
    vm: EditorViewModel,
    node: MaterialNodeUi,
    images: List<ImageUi>,
    recent: List<String>
) {
    val params = node.params
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(FlatShape)
            .background(Kz.Panel)
            .border(1.dp, Kz.Border, FlatShape)
            .padding(5.dp),
        verticalArrangement = Arrangement.spacedBy(3.dp)
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                text = nodeTitle(node),
                style = MaterialTheme.typography.labelMedium.copy(fontWeight = FontWeight.SemiBold),
                color = Kz.Paper,
                modifier = Modifier.weight(1f)
            )
            if (node.type != 0 && node.type != 1) {
                IconButton(
                    kind = KIconKind.Trash,
                    onClick = { vm.removeMaterialNode(node.id) },
                    boxSize = 18,
                    iconSize = 10
                )
            }
        }
        fun commitParam(index: Int, value: Float) {
            val next = node.params.copyOf()
            if (index >= 0 && index < next.size) next[index] = value
            vm.updateMaterialNode(node.id, next, node.colorA, node.colorB)
        }
        when (node.type) {
            1 -> {
                NodeSlider("Metálico", params.getOrElse(0) { 0f }, 0f..1f) { commitParam(0, it) }
                NodeSlider("Rugosidade", params.getOrElse(1) { 0f }, 0f..1f) { commitParam(1, it) }
                NodeSlider("Emissão", params.getOrElse(2) { 0f }, 0f..20f, { formatDecimal(it, 1) }) {
                    commitParam(2, it)
                }
                NodeSlider("Alfa", params.getOrElse(3) { 1f }, 0f..1f) { commitParam(3, it) }
                NodeSlider("Oclusão", params.getOrElse(4) { 1f }, 0f..1f) { commitParam(4, it) }
                NodeColorRow("Cor base", node.colorA, recent) { rgb ->
                    vm.updateMaterialNode(node.id, node.params.copyOf(), rgb, node.colorB)
                }
                NodeColorRow("Emissivo", node.colorB, recent) { rgb ->
                    vm.updateMaterialNode(node.id, node.params.copyOf(), node.colorA, rgb)
                }
            }
            2 -> {
                val raw = params.getOrElse(0) { -1f }
                val current = if (raw >= 0f) (raw + 0.5f).roundToInt() else -1
                ImagePickerRow("Imagem", current, images) { commitParam(0, it.toFloat()) }
            }
            3 -> {
                Text(
                    text = "Usa a camada UV ativa da malha.",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted
                )
            }
            4 -> {
                NodeSlider("Escala U", params.getOrElse(0) { 1f }, -4f..4f) { commitParam(0, it) }
                NodeSlider("Escala V", params.getOrElse(1) { 1f }, -4f..4f) { commitParam(1, it) }
                NodeSlider("Desloc. U", params.getOrElse(2) { 0f }, -2f..2f) { commitParam(2, it) }
                NodeSlider("Desloc. V", params.getOrElse(3) { 0f }, -2f..2f) { commitParam(3, it) }
                val rotDeg = Math.toDegrees(params.getOrElse(4) { 0f }.toDouble()).toFloat()
                NodeSlider("Rotação", rotDeg, -180f..180f, { "${formatDecimal(it, 0)}°" }) {
                    commitParam(4, Math.toRadians(it.toDouble()).toFloat())
                }
                val mode = params.getOrElse(5) { 0f }.roundToInt().coerceIn(0, 4)
                MapModeButtons(current = mode) { commitParam(5, it.toFloat()) }
            }
            5 -> {
                val mode = params.getOrElse(0) { 0f }.roundToInt().coerceIn(0, MIX_MODE_NAMES.lastIndex)
                FlatButton(
                    text = "Modo: ${MIX_MODE_NAMES[mode]}",
                    onClick = { commitParam(0, ((mode + 1) % MIX_MODE_NAMES.size).toFloat()) },
                    modifier = Modifier.fillMaxWidth(),
                    height = 20
                )
                NodeSlider("Fac", params.getOrElse(1) { 0.5f }, 0f..1f) { commitParam(1, it) }
                NodeColorRow("A", node.colorA, recent) { rgb ->
                    vm.updateMaterialNode(node.id, node.params.copyOf(), rgb, node.colorB)
                }
                NodeColorRow("B", node.colorB, recent) { rgb ->
                    vm.updateMaterialNode(node.id, node.params.copyOf(), node.colorA, rgb)
                }
            }
            6 -> {
                NodeSlider("Pos A", params.getOrElse(0) { 0f }, 0f..1f) { commitParam(0, it) }
                NodeSlider("Pos B", params.getOrElse(1) { 1f }, 0f..1f) { commitParam(1, it) }
                NodeSlider("Fac", params.getOrElse(2) { 0.5f }, 0f..1f) { commitParam(2, it) }
                NodeColorRow("A", node.colorA, recent) { rgb ->
                    vm.updateMaterialNode(node.id, node.params.copyOf(), rgb, node.colorB)
                }
                NodeColorRow("B", node.colorB, recent) { rgb ->
                    vm.updateMaterialNode(node.id, node.params.copyOf(), node.colorA, rgb)
                }
            }
            7 -> {
                val op = params.getOrElse(0) { 0f }.roundToInt().coerceIn(0, MATH_OP_NAMES.lastIndex)
                FlatButton(
                    text = "Operação: ${MATH_OP_NAMES[op]}",
                    onClick = { commitParam(0, ((op + 1) % MATH_OP_NAMES.size).toFloat()) },
                    modifier = Modifier.fillMaxWidth(),
                    height = 20
                )
                NodeSlider("A", params.getOrElse(1) { 0f }, -4f..4f, { formatDecimal(it, 2) }) {
                    commitParam(1, it)
                }
                NodeSlider("B", params.getOrElse(2) { 1f }, -4f..4f, { formatDecimal(it, 2) }) {
                    commitParam(2, it)
                }
                KzCheckbox(
                    checked = params.getOrElse(3) { 0f } > 0.5f,
                    onCheckedChange = { commitParam(3, if (it) 1f else 0f) },
                    label = "Limitar a 0..1"
                )
            }
            8 -> {
                NodeSlider("Força", params.getOrElse(0) { 1f }, 0f..4f) { commitParam(0, it) }
                NodeSlider("Distância", params.getOrElse(1) { 1f }, 0f..4f) { commitParam(1, it) }
                NodeSlider("Altura padrão", params.getOrElse(2) { 0.5f }, 0f..1f) { commitParam(2, it) }
            }
            9 -> {
                NodeSlider("Força", params.getOrElse(0) { 1f }, 0f..2f) { commitParam(0, it) }
            }
            else -> {
                Text(
                    text = "Conecte um nó Principled à entrada Superfície.",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted
                )
            }
        }
    }
}

@Composable
private fun LinkCreator(vm: EditorViewModel, mat: MaterialUi) {
    val sourceNodes = mat.nodes.filter { NODE_OUTPUTS.getOrElse(it.type) { emptyList() }.isNotEmpty() }
    val targetNodes = mat.nodes.filter { NODE_INPUTS.getOrElse(it.type) { emptyList() }.isNotEmpty() }
    var srcPos by remember(mat.nodes.size) { mutableIntStateOf(0) }
    var dstPos by remember(mat.nodes.size) { mutableIntStateOf(0) }
    var srcSocket by remember(mat.nodes.size) { mutableIntStateOf(0) }
    var dstSocket by remember(mat.nodes.size) { mutableIntStateOf(0) }
    if (sourceNodes.isEmpty() || targetNodes.isEmpty()) return
    val srcListIndex = srcPos.coerceIn(0, sourceNodes.lastIndex)
    val dstListIndex = dstPos.coerceIn(0, targetNodes.lastIndex)
    val srcNode = sourceNodes[srcListIndex]
    val dstNode = targetNodes[dstListIndex]
    val outNames = NODE_OUTPUTS.getOrElse(srcNode.type) { emptyList() }
    val inNames = NODE_INPUTS.getOrElse(dstNode.type) { emptyList() }
    val outIndex = srcSocket.coerceIn(0, (outNames.size - 1).coerceAtLeast(0))
    val inIndex = dstSocket.coerceIn(0, (inNames.size - 1).coerceAtLeast(0))
    FieldLabel("Adicionar conexão")
    StepperRow(
        label = "De",
        value = nodeTitle(srcNode),
        onPrev = {
            srcPos = (srcListIndex - 1 + sourceNodes.size) % sourceNodes.size
            srcSocket = 0
        },
        onNext = {
            srcPos = (srcListIndex + 1) % sourceNodes.size
            srcSocket = 0
        }
    )
    StepperRow(
        label = "Saída",
        value = outNames.getOrElse(outIndex) { "Saída" },
        onPrev = { srcSocket = (outIndex - 1 + outNames.size) % outNames.size },
        onNext = { srcSocket = (outIndex + 1) % outNames.size }
    )
    StepperRow(
        label = "Para",
        value = nodeTitle(dstNode),
        onPrev = {
            dstPos = (dstListIndex - 1 + targetNodes.size) % targetNodes.size
            dstSocket = 0
        },
        onNext = {
            dstPos = (dstListIndex + 1) % targetNodes.size
            dstSocket = 0
        }
    )
    StepperRow(
        label = "Entrada",
        value = inNames.getOrElse(inIndex) { "Entrada" },
        onPrev = { dstSocket = (inIndex - 1 + inNames.size) % inNames.size },
        onNext = { dstSocket = (inIndex + 1) % inNames.size }
    )
    Spacer(Modifier.height(1.dp))
    FlatButton(
        text = "Conectar",
        onClick = { vm.addMaterialLink(srcNode.id, outIndex, dstNode.id, inIndex) },
        modifier = Modifier.fillMaxWidth(),
        height = 22
    )
}

@Composable
fun MaterialAdvancedSection(vm: EditorViewModel, mat: MaterialUi, slot: Int) {
    val images = vm.scene.images
    val recent = if (vm.recentColors.isEmpty()) DEFAULT_RECENT_COLORS else vm.recentColors
    val imageLauncher = rememberLauncherForActivityResult(ActivityResultContracts.GetContent()) { uri ->
        if (uri != null) vm.importImageFromUri(uri)
    }
    HDivider()
    Spacer(Modifier.height(6.dp))
    FieldLabel("Emissivo e opacidade")
    Spacer(Modifier.height(2.dp))
    NodeColorRow("Emissivo", mat.emissive, recent) { rgb ->
        vm.setMaterialEmissiveColor(slot, rgbToHex(rgb[0], rgb[1], rgb[2]))
    }
    NodeSlider("Opacidade", mat.opacity, 0f..1f) { vm.setMaterialOpacity(slot, it) }
    NodeSlider("Emissão", mat.emission, 0f..20f, { formatDecimal(it, 1) }) { vm.setMaterialEmission(slot, it) }
    Spacer(Modifier.height(6.dp))
    KzCheckbox(
        checked = mat.useNodes,
        onCheckedChange = { vm.setMaterialNodesEnabled(it) },
        label = "Usar nós do material"
    )
    Spacer(Modifier.height(4.dp))
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        FlatButton(
            text = "Importar imagem",
            onClick = { imageLauncher.launch("image/*") },
            modifier = Modifier.weight(1f),
            height = 22
        )
        if (mat.useNodes) {
            FlatButton(
                text = "Grafo padrão",
                onClick = { vm.resetMaterialGraph() },
                modifier = Modifier.weight(1f),
                height = 22
            )
        }
    }
    if (mat.useNodes) {
        Spacer(Modifier.height(3.dp))
        Text(
            text = "O grafo controla cor, mapas e mapeamento. Imagens criadas aparecem no nó Imagem.",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted
        )
        Spacer(Modifier.height(4.dp))
        AddNodeMenu(vm)
        Spacer(Modifier.height(4.dp))
        Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
            mat.nodes.forEach { node ->
                MaterialNodeCard(vm = vm, node = node, images = images, recent = recent)
            }
        }
        Spacer(Modifier.height(6.dp))
        FieldLabel("Conexões (${mat.links.size})")
        Spacer(Modifier.height(3.dp))
        Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
            mat.links.forEachIndexed { index, link ->
                val fromNode = mat.nodes.firstOrNull { it.id == link.fromNode }
                val toNode = mat.nodes.firstOrNull { it.id == link.toNode }
                val fromTitle = fromNode?.let { nodeTitle(it) } ?: "Nó ${link.fromNode}"
                val toTitle = toNode?.let { nodeTitle(it) } ?: "Nó ${link.toNode}"
                val outName = NODE_OUTPUTS.getOrElse(fromNode?.type ?: 0) { emptyList() }
                    .getOrElse(link.fromSocket) { "Saída" }
                val inName = NODE_INPUTS.getOrElse(toNode?.type ?: 0) { emptyList() }
                    .getOrElse(link.toSocket) { "Entrada" }
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    Text(
                        text = "$fromTitle ($outName) → $toTitle ($inName)",
                        style = MaterialTheme.typography.labelSmall,
                        color = Kz.PaperDim,
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.weight(1f)
                    )
                    IconButton(
                        kind = KIconKind.Trash,
                        onClick = { vm.removeMaterialLink(index) },
                        boxSize = 18,
                        iconSize = 10
                    )
                }
            }
        }
        Spacer(Modifier.height(4.dp))
        LinkCreator(vm = vm, mat = mat)
    } else {
        Spacer(Modifier.height(6.dp))
        FieldLabel("Mapas de textura")
        Spacer(Modifier.height(3.dp))
        ImagePickerRow("Base", mat.image, images) { vm.setMaterialImage(slot, 0, it) }
        ImagePickerRow("Normal", mat.normalImage, images) { vm.setMaterialImage(slot, 1, it) }
        ImagePickerRow("MR", mat.mrImage, images) { vm.setMaterialImage(slot, 2, it) }
        ImagePickerRow("Oclusão", mat.occlusionImage, images) { vm.setMaterialImage(slot, 3, it) }
        NodeSlider("Força normal", mat.normalStrength, 0f..4f) { vm.setMaterialNormalStrength(slot, it) }
        NodeSlider("Força oclusão", mat.occlusionStrength, 0f..1f) { vm.setMaterialOcclusionStrength(slot, it) }
        Spacer(Modifier.height(6.dp))
        FieldLabel("Mapeamento")
        Spacer(Modifier.height(3.dp))
        MapModeButtons(current = mat.mapMode) { vm.setMaterialMapMode(slot, it) }
        Spacer(Modifier.height(2.dp))
        NodeSlider("Escala U", mat.scaleU, -4f..4f) { vm.setMaterialScaleU(slot, it) }
        NodeSlider("Escala V", mat.scaleV, -4f..4f) { vm.setMaterialScaleV(slot, it) }
        NodeSlider("Desloc. U", mat.offsetU, -2f..2f) { vm.setMaterialOffsetU(slot, it) }
        NodeSlider("Desloc. V", mat.offsetV, -2f..2f) { vm.setMaterialOffsetV(slot, it) }
        NodeSlider(
            "Rotação",
            Math.toDegrees(mat.rotation.toDouble()).toFloat(),
            -180f..180f,
            { "${formatDecimal(it, 0)}°" }
        ) {
            vm.setMaterialRotation(slot, Math.toRadians(it.toDouble()).toFloat())
        }
    }
    Spacer(Modifier.height(8.dp))
    FieldLabel("Texturas procedurais")
    Spacer(Modifier.height(3.dp))
    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
        for (rowIndex in 0 until 4) {
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                for (colIndex in 0 until 2) {
                    val kind = rowIndex * 2 + colIndex
                    if (kind < PROCEDURAL_NAMES.size) {
                        FlatButton(
                            text = PROCEDURAL_NAMES[kind],
                            onClick = { vm.addProceduralTexture(kind) },
                            modifier = Modifier.weight(1f),
                            height = 21
                        )
                    } else {
                        Spacer(Modifier.weight(1f))
                    }
                }
            }
        }
    }
    if (images.isNotEmpty()) {
        Spacer(Modifier.height(3.dp))
        Text(
            text = "Imagens na cena: ${images.size}. Escolha nos seletores ou no nó Imagem.",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Muted
        )
    }
}
