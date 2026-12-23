package me.kizuristudio.caligomodeler

import androidx.compose.foundation.BorderStroke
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
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

val OBJECT_PALETTE = listOf(
    "#F2EBDD", "#FF6B3D", "#E9C46A", "#45B08C", "#4C9FD8", "#6694F5",
    "#A78BFA", "#E5533D", "#B08968", "#8C8577", "#4A443B", "#24201B"
)

@Composable
private fun kzFieldColors() = OutlinedTextFieldDefaults.colors(
    focusedTextColor = Kz.Paper,
    unfocusedTextColor = Kz.Paper,
    cursorColor = Kz.Ember,
    focusedBorderColor = Kz.Ember,
    unfocusedBorderColor = Kz.Border,
    focusedLabelColor = Kz.Ember,
    unfocusedLabelColor = Kz.Muted,
    focusedContainerColor = Kz.InkLift,
    unfocusedContainerColor = Kz.InkLift
)

@Composable
fun KzAlert(
    title: String,
    text: String,
    confirmLabel: String,
    onConfirm: () -> Unit,
    onDismiss: () -> Unit,
    danger: Boolean = false
) {
    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = Kz.Panel,
        titleContentColor = Kz.Paper,
        textContentColor = Kz.PaperDim,
        shape = RoundedCornerShape(18.dp),
        title = { Text(title, style = MaterialTheme.typography.titleLarge) },
        text = { Text(text, style = MaterialTheme.typography.bodyMedium) },
        confirmButton = {
            TextButton(onClick = onConfirm) {
                Text(
                    confirmLabel,
                    style = MaterialTheme.typography.labelLarge,
                    color = if (danger) Kz.Danger else Kz.Ember
                )
            }
        },
        dismissButton = {
            TextButton(onClick = onDismiss) {
                Text("Cancelar", style = MaterialTheme.typography.labelLarge, color = Kz.Muted)
            }
        }
    )
}

// ---- Cena sheet ------------------------------------------------------------

@Composable
fun CenaSheetContent(vm: EditorViewModel, onClose: () -> Unit) {
    SheetHeader(
        title = "Cena",
        subtitle = "${vm.scene.objects.size} objetos · ${vm.scene.stats.tris} triângulos",
        onClose = onClose
    )
    SectionLabel("Adicionar primitiva")
    Spacer(Modifier.height(8.dp))
    val icons = listOf(
        KIconKind.Cube, KIconKind.Sphere, KIconKind.Cylinder,
        KIconKind.Cone, KIconKind.Torus, KIconKind.Plane
    )
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        for (row in 0 until 2) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                for (col in 0 until 3) {
                    val type = row * 3 + col
                    PrimitiveTile(
                        name = PRIMITIVE_NAMES[type],
                        icon = icons[type],
                        modifier = Modifier.weight(1f)
                    ) { vm.addPrimitive(type) }
                }
            }
        }
    }
    Spacer(Modifier.height(20.dp))
    SectionLabel("Objetos")
    Spacer(Modifier.height(8.dp))
    if (vm.scene.objects.isEmpty()) {
        Text(
            text = "Nenhum objeto na cena. Adicione uma primitiva acima.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(vertical = 10.dp)
        )
    }
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        vm.scene.objects.forEachIndexed { index, obj ->
            ObjectRow(vm, index, obj)
        }
    }
    Spacer(Modifier.height(10.dp))
}

@Composable
private fun PrimitiveTile(
    name: String,
    icon: KIconKind,
    modifier: Modifier = Modifier,
    onClick: () -> Unit
) {
    val shape = RoundedCornerShape(12.dp)
    Column(
        modifier = modifier
            .height(74.dp)
            .clip(shape)
            .background(Kz.PanelHigh)
            .border(1.dp, Kz.Border, shape)
            .clickable(onClick = onClick),
        verticalArrangement = Arrangement.Center,
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        KIcon(kind = icon, tint = Kz.PaperDim, size = 24, stroke = 1.6f)
        Spacer(Modifier.height(6.dp))
        Text(
            text = name,
            style = MaterialTheme.typography.labelMedium,
            color = Kz.PaperDim
        )
    }
}

@Composable
private fun ObjectRow(vm: EditorViewModel, index: Int, obj: ObjectUi) {
    val active = vm.scene.active == index
    val shape = RoundedCornerShape(12.dp)
    val dotColor = Color(android.graphics.Color.parseColor(obj.colorHex))
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(shape)
            .background(if (active) Kz.PanelHigh else Kz.Panel)
            .border(1.dp, if (active) Kz.Ember.copy(alpha = 0.75f) else Kz.Border, shape)
            .clickable { vm.selectObject(index) }
            .padding(horizontal = 10.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            modifier = Modifier
                .size(11.dp)
                .clip(CircleShape)
                .background(dotColor)
        )
        Spacer(Modifier.width(10.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = obj.name,
                style = MaterialTheme.typography.titleSmall,
                color = if (obj.visible) Kz.Paper else Kz.Muted,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
            val modSuffix = if (obj.modifiers.isNotEmpty()) " · ${obj.modifiers.size} mod" else ""
            Text(
                text = "${obj.verts} v · ${obj.faces} f$modSuffix",
                style = MaterialTheme.typography.bodySmall,
                color = Kz.Muted,
                maxLines = 1
            )
        }
        IconTap(
            kind = if (obj.visible) KIconKind.Eye else KIconKind.EyeOff,
            onClick = { vm.toggleVisibility(index) },
            boxSize = 32,
            iconSize = 15,
            tint = if (obj.visible) Kz.PaperDim else Kz.MutedDark,
            background = Kz.Panel
        )
        Spacer(Modifier.width(4.dp))
        IconTap(
            kind = KIconKind.Copy,
            onClick = { vm.duplicateObject(index) },
            boxSize = 32,
            iconSize = 15,
            tint = Kz.PaperDim,
            background = Kz.Panel
        )
        Spacer(Modifier.width(4.dp))
        IconTap(
            kind = KIconKind.Trash,
            onClick = { vm.deleteObject(index) },
            boxSize = 32,
            iconSize = 15,
            tint = Kz.Danger,
            background = Kz.Panel
        )
    }
}

// ---- Objeto sheet ----------------------------------------------------------

@Composable
fun ObjetoSheetContent(vm: EditorViewModel, onClose: () -> Unit) {
    val active = vm.scene.objects.getOrNull(vm.scene.active)
    SheetHeader(
        title = "Objeto",
        subtitle = active?.let { "${it.verts} vértices · ${it.faces} faces" } ?: "Nenhum objeto selecionado",
        onClose = onClose
    )
    if (active == null) {
        Text(
            text = "Selecione ou adicione um objeto na aba Cena para editar nome, cor, material e modificadores.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(vertical = 12.dp)
        )
        return
    }

    var nameText by remember(active.name) { mutableStateOf(active.name) }
    OutlinedTextField(
        value = nameText,
        onValueChange = { nameText = it.take(32) },
        modifier = Modifier.fillMaxWidth(),
        singleLine = true,
        label = { Text("Nome", style = MaterialTheme.typography.labelMedium) },
        textStyle = MaterialTheme.typography.bodyMedium.copy(color = Kz.Paper),
        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
        keyboardActions = KeyboardActions(onDone = { vm.renameActiveObject(nameText) }),
        shape = RoundedCornerShape(10.dp),
        colors = kzFieldColors(),
        trailingIcon = {
            if (nameText.trim() != active.name && nameText.isNotBlank()) {
                IconTap(
                    kind = KIconKind.Check,
                    onClick = { vm.renameActiveObject(nameText) },
                    boxSize = 30,
                    iconSize = 14,
                    background = Kz.Ember,
                    borderColor = Kz.Ember,
                    tint = Kz.Ink
                )
            }
        }
    )

    Spacer(Modifier.height(16.dp))
    SectionLabel("Cor")
    Spacer(Modifier.height(8.dp))
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        OBJECT_PALETTE.chunked(6).forEach { rowColors ->
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                rowColors.forEach { hex ->
                    ColorSwatch(
                        hex = hex,
                        selected = active.colorHex.equals(hex, ignoreCase = true),
                        onClick = { vm.setObjectColor(hex) }
                    )
                }
            }
        }
    }

    Spacer(Modifier.height(16.dp))
    SectionLabel("Material")
    Spacer(Modifier.height(6.dp))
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

    Spacer(Modifier.height(10.dp))
    SectionLabel("Transformação")
    Spacer(Modifier.height(6.dp))
    Row(verticalAlignment = Alignment.CenterVertically) {
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = "POSIÇÃO  ${formatSigned(active.pos[0])}  ${formatSigned(active.pos[1])}  ${formatSigned(active.pos[2])}",
                style = MaterialTheme.typography.bodySmall,
                color = Kz.PaperDim
            )
            Spacer(Modifier.height(2.dp))
            Text(
                text = "ESCALA   ${formatDecimal(active.scale[0])}  ${formatDecimal(active.scale[1])}  ${formatDecimal(active.scale[2])}",
                style = MaterialTheme.typography.bodySmall,
                color = Kz.PaperDim
            )
        }
        KzButton(text = "Limpar", onClick = { vm.resetActiveTransform() }, icon = KIconKind.Undo)
    }

    Spacer(Modifier.height(16.dp))
    SectionLabel("Modificadores")
    Spacer(Modifier.height(8.dp))
    if (active.modifiers.isEmpty()) {
        Text(
            text = "Nenhum modificador. Espelhe, repita ou arredonde a malha sem destruir a geometria base.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(bottom = 8.dp)
        )
    }
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        active.modifiers.forEachIndexed { index, modifier ->
            ModifierCard(vm, index, modifier)
        }
    }
    Spacer(Modifier.height(10.dp))
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        for (type in 0..2) {
            ChipButton(
                text = MODIFIER_NAMES[type],
                selected = false,
                onClick = { vm.addModifier(type) },
                modifier = Modifier.weight(1f),
                leading = { KIcon(KIconKind.Plus, tint = Kz.Ember, size = 12, stroke = 2.2f) }
            )
        }
    }
    Spacer(Modifier.height(10.dp))
}

@Composable
private fun ModifierCard(vm: EditorViewModel, index: Int, modifier: ModifierUi) {
    val shape = RoundedCornerShape(12.dp)
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(shape)
            .background(Kz.PanelHigh)
            .border(1.dp, Kz.Border, shape)
            .padding(12.dp)
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                text = MODIFIER_NAMES.getOrElse(modifier.type) { "Modificador" },
                style = MaterialTheme.typography.titleSmall,
                color = if (modifier.enabled) Kz.Paper else Kz.Muted,
                modifier = Modifier.weight(1f)
            )
            KzToggle(
                checked = modifier.enabled,
                onCheckedChange = { vm.setModifierEnabled(index, it) }
            )
            Spacer(Modifier.width(8.dp))
            IconTap(
                kind = KIconKind.Close,
                onClick = { vm.removeModifier(index) },
                boxSize = 30,
                iconSize = 13,
                tint = Kz.Muted,
                background = Kz.Panel
            )
        }
        Spacer(Modifier.height(10.dp))

        when (modifier.type) {
            MODIFIER_MIRROR -> {
                val mask = modifier.params[0].toInt()
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    Text(
                        text = "Eixos",
                        style = MaterialTheme.typography.labelMedium,
                        color = Kz.PaperDim,
                        modifier = Modifier.weight(1f)
                    )
                    for (axisIndex in 0..2) {
                        val bit = 1 shl axisIndex
                        ChipButton(
                            text = AXIS_NAMES[axisIndex + 1],
                            selected = (mask and bit) != 0,
                            onClick = { vm.setModifierParam(index, 0, (mask xor bit).toFloat()) }
                        )
                    }
                }
            }
            MODIFIER_ARRAY -> {
                val count = modifier.params[0].toInt().coerceIn(2, 64)
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        text = "Cópias",
                        style = MaterialTheme.typography.labelMedium,
                        color = Kz.PaperDim,
                        modifier = Modifier.weight(1f)
                    )
                    Stepper(
                        valueText = count.toString(),
                        onMinus = { if (count > 2) vm.setModifierParam(index, 0, (count - 1).toFloat()) },
                        onPlus = { if (count < 32) vm.setModifierParam(index, 0, (count + 1).toFloat()) },
                        canMinus = count > 2,
                        canPlus = count < 32
                    )
                }
                Spacer(Modifier.height(6.dp))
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
                val level = modifier.params[0].toInt().coerceIn(1, 2)
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    Text(
                        text = "Nível",
                        style = MaterialTheme.typography.labelMedium,
                        color = Kz.PaperDim,
                        modifier = Modifier.weight(1f)
                    )
                    for (option in 1..2) {
                        ChipButton(
                            text = option.toString(),
                            selected = level == option,
                            onClick = { vm.setModifierParam(index, 0, option.toFloat()) }
                        )
                    }
                }
            }
        }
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

// ---- Arquivo sheet ---------------------------------------------------------

@Composable
fun ArquivoSheetContent(
    vm: EditorViewModel,
    onClose: () -> Unit,
    onImport: () -> Unit,
    onAbout: () -> Unit
) {
    var nameText by remember { mutableStateOf(vm.scene.name) }
    var confirmNew by remember { mutableStateOf(false) }
    var deleteCandidate by remember { mutableStateOf<ProjectInfo?>(null) }

    SheetHeader(
        title = "Arquivo",
        subtitle = "Projetos, importação e exportação",
        onClose = onClose
    )

    OutlinedTextField(
        value = nameText,
        onValueChange = { nameText = it.take(40) },
        modifier = Modifier.fillMaxWidth(),
        singleLine = true,
        label = { Text("Nome do projeto", style = MaterialTheme.typography.labelMedium) },
        textStyle = MaterialTheme.typography.bodyMedium.copy(color = Kz.Paper),
        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
        keyboardActions = KeyboardActions(onDone = { vm.setDocumentName(nameText) }),
        shape = RoundedCornerShape(10.dp),
        colors = kzFieldColors()
    )

    Spacer(Modifier.height(10.dp))
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        KzButton(
            text = "Salvar",
            onClick = {
                vm.setDocumentName(nameText)
                onClose()
                vm.saveProject(false)
            },
            primary = true,
            icon = KIconKind.Check,
            modifier = Modifier.weight(1f)
        )
        KzButton(
            text = "Salvar como",
            onClick = {
                vm.setDocumentName(nameText)
                onClose()
                vm.saveProject(true)
            },
            icon = KIconKind.Copy,
            modifier = Modifier.weight(1f)
        )
    }
    Spacer(Modifier.height(8.dp))
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        KzButton(
            text = "Novo projeto",
            onClick = { confirmNew = true },
            icon = KIconKind.Plus,
            modifier = Modifier.weight(1f)
        )
        KzButton(
            text = "Importar OBJ/STL",
            onClick = onImport,
            icon = KIconKind.File,
            modifier = Modifier.weight(1f)
        )
    }

    Spacer(Modifier.height(18.dp))
    SectionLabel("Exportar modelo")
    Spacer(Modifier.height(8.dp))
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        val formats = listOf(
            Triple(EXPORT_OBJ, "OBJ", "Wavefront"),
            Triple(EXPORT_STL, "STL", "Impressão 3D"),
            Triple(EXPORT_GLB, "GLB", "glTF binário")
        )
        formats.forEach { (format, label, _) ->
            Column(
                modifier = Modifier
                    .weight(1f)
                    .clip(RoundedCornerShape(12.dp))
                    .background(Kz.PanelHigh)
                    .border(1.dp, Kz.Border, RoundedCornerShape(12.dp))
                    .clickable {
                        onClose()
                        vm.exportModel(format)
                    }
                    .padding(vertical = 10.dp),
                horizontalAlignment = Alignment.CenterHorizontally
            ) {
                Text(
                    text = label,
                    style = MaterialTheme.typography.titleMedium,
                    color = Kz.Ember
                )
                Text(
                    text = "para Downloads",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Muted
                )
            }
        }
    }

    Spacer(Modifier.height(18.dp))
    SectionLabel("Projetos salvos (${vm.projects.size})")
    Spacer(Modifier.height(8.dp))
    if (vm.projects.isEmpty()) {
        Text(
            text = "Nenhum projeto salvo ainda. Toque em Salvar para guardar este projeto no aparelho.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.Muted,
            modifier = Modifier.padding(bottom = 8.dp)
        )
    }
    val dateFormat = remember { SimpleDateFormat("dd/MM/yyyy HH:mm", Locale("pt", "BR")) }
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        vm.projects.forEach { info ->
            val shape = RoundedCornerShape(12.dp)
            val isCurrent = vm.currentFile == info.fileName
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(shape)
                    .background(if (isCurrent) Kz.PanelHigh else Kz.Panel)
                    .border(1.dp, if (isCurrent) Kz.Ember.copy(alpha = 0.6f) else Kz.Border, shape)
                    .clickable {
                        onClose()
                        vm.openProject(info)
                    }
                    .padding(horizontal = 12.dp, vertical = 9.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                KIcon(kind = KIconKind.File, tint = Kz.PaperDim, size = 17)
                Spacer(Modifier.width(10.dp))
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = info.title,
                        style = MaterialTheme.typography.titleSmall,
                        color = Kz.Paper,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                    Text(
                        text = dateFormat.format(Date(info.modified)),
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.Muted
                    )
                }
                IconTap(
                    kind = KIconKind.Trash,
                    onClick = { deleteCandidate = info },
                    boxSize = 32,
                    iconSize = 15,
                    tint = Kz.Danger,
                    background = Kz.Panel
                )
            }
        }
    }

    Spacer(Modifier.height(16.dp))
    KzButton(
        text = "Sobre o Caligo Modeler",
        onClick = onAbout,
        icon = KIconKind.Info,
        modifier = Modifier.fillMaxWidth()
    )
    Spacer(Modifier.height(8.dp))

    if (confirmNew) {
        KzAlert(
            title = "Novo projeto",
            text = "O projeto atual será fechado e as alterações não salvas serão perdidas. Continuar?",
            confirmLabel = "Criar novo",
            onConfirm = {
                confirmNew = false
                onClose()
                vm.newDocument()
            },
            onDismiss = { confirmNew = false }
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
fun ValueParamDialog(
    title: String,
    description: String,
    label: String,
    initial: Float,
    range: ClosedFloatingPointRange<Float>,
    confirmLabel: String = "Aplicar",
    onConfirm: (Float) -> Unit,
    onDismiss: () -> Unit
) {
    var value by remember { mutableFloatStateOf(initial.coerceIn(range.start, range.endInclusive)) }
    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = Kz.Panel,
        shape = RoundedCornerShape(18.dp),
        title = {
            Column {
                Text(title, style = MaterialTheme.typography.titleLarge, color = Kz.Paper)
                Spacer(Modifier.height(2.dp))
                Text(description, style = MaterialTheme.typography.bodySmall, color = Kz.Muted)
            }
        },
        text = {
            Column {
                Row(verticalAlignment = Alignment.Bottom) {
                    Text(
                        text = formatDecimal(value, 2),
                        style = MaterialTheme.typography.bodyLarge.copy(
                            fontFamily = PlexMono,
                            fontWeight = FontWeight.Bold,
                            fontSize = 34.sp
                        ),
                        color = Kz.Ember
                    )
                    Spacer(Modifier.width(6.dp))
                    Text(
                        text = label,
                        style = MaterialTheme.typography.labelMedium,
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
            }
        },
        confirmButton = {
            TextButton(onClick = { onConfirm(value) }) {
                Text(confirmLabel, style = MaterialTheme.typography.labelLarge, color = Kz.Ember)
            }
        },
        dismissButton = {
            TextButton(onClick = onDismiss) {
                Text("Cancelar", style = MaterialTheme.typography.labelLarge, color = Kz.Muted)
            }
        }
    )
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
            shape = RoundedCornerShape(22.dp),
            color = Kz.Panel,
            border = BorderStroke(1.dp, Kz.Border),
            modifier = Modifier.fillMaxWidth()
        ) {
            Column(modifier = Modifier.padding(20.dp)) {
                Text(title, style = MaterialTheme.typography.titleLarge, color = Kz.Paper)
                Text(subtitle, style = MaterialTheme.typography.bodySmall, color = Kz.Muted)
                Spacer(Modifier.height(12.dp))
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(12.dp))
                        .background(Kz.InkLift)
                        .border(1.dp, Kz.Border, RoundedCornerShape(12.dp))
                        .padding(horizontal = 14.dp, vertical = 12.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(
                        text = buffer,
                        style = MaterialTheme.typography.bodyLarge.copy(
                            fontFamily = PlexMono,
                            fontWeight = FontWeight.Bold,
                            fontSize = 30.sp
                        ),
                        color = if (valid) Kz.Ember else Kz.Danger,
                        maxLines = 1,
                        modifier = Modifier.weight(1f)
                    )
                    Text(
                        text = if (range != null) "${formatDecimal(range.start, 2)} a ${formatDecimal(range.endInclusive, 2)}" else "",
                        style = MaterialTheme.typography.labelSmall,
                        color = Kz.Muted
                    )
                }
                Spacer(Modifier.height(12.dp))

                val rows = listOf(
                    listOf("7", "8", "9", "C"),
                    listOf("4", "5", "6", "DEL"),
                    listOf("1", "2", "3", ".")
                )
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    rows.forEach { row ->
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(8.dp)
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
                        horizontalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        KeypadKey(
                            label = "0",
                            modifier = Modifier.weight(2f),
                            enabled = true
                        ) { press("0") }
                        KeypadKey(
                            label = "+/-",
                            modifier = Modifier.weight(2f),
                            enabled = allowNegative
                        ) { press("+/-") }
                    }
                }
                if (!valid) {
                    Spacer(Modifier.height(8.dp))
                    Text(
                        text = when {
                            parsed == null -> "Digite um número válido."
                            !allowNegative && parsed < 0f -> "Use um valor maior que zero."
                            else -> "Valor fora do intervalo permitido."
                        },
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.Danger
                    )
                }
                Spacer(Modifier.height(14.dp))
                KzButton(
                    text = confirmLabel,
                    onClick = { if (valid && parsed != null) onConfirm(parsed) },
                    enabled = valid,
                    primary = true,
                    modifier = Modifier.fillMaxWidth()
                )
                Spacer(Modifier.height(4.dp))
                TextButton(
                    onClick = onDismiss,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text("Cancelar", style = MaterialTheme.typography.labelLarge, color = Kz.Muted)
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
    val shape = RoundedCornerShape(12.dp)
    val isSymbol = label == "C" || label == "DEL" || label == "+/-" || label == "."
    Box(
        modifier = modifier
            .height(50.dp)
            .clip(shape)
            .background(if (enabled) Kz.PanelHigh else Kz.Panel)
            .border(1.dp, Kz.Border, shape)
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = label,
            style = if (isSymbol) {
                MaterialTheme.typography.labelLarge.copy(fontWeight = FontWeight.Bold)
            } else {
                MaterialTheme.typography.titleLarge.copy(fontSize = 20.sp)
            },
            color = if (enabled) (if (label == "C" || label == "DEL") Kz.Ember else Kz.Paper) else Kz.MutedDark,
            textAlign = TextAlign.Center
        )
    }
}

// ---- Onboarding and about --------------------------------------------------

@Composable
fun OnboardingCard(onStart: () -> Unit, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(20.dp)
    Column(
        modifier = modifier
            .fillMaxWidth()
            .clip(shape)
            .background(Kz.Panel)
            .border(1.dp, Kz.BorderStrong, shape)
            .padding(20.dp)
    ) {
        Text(
            text = "KIZURI STUDIO · CALIGO MODELER",
            style = MaterialTheme.typography.labelSmall,
            color = Kz.Ember
        )
        Spacer(Modifier.height(8.dp))
        Text(
            text = "Bem-vindo ao Caligo",
            style = MaterialTheme.typography.displayMedium,
            fontStyle = FontStyle.Italic,
            color = Kz.Paper
        )
        Spacer(Modifier.height(6.dp))
        Text(
            text = "Modelagem poligonal no celular. Comece por um cubo e esculpa o que vier depois.",
            style = MaterialTheme.typography.bodySmall,
            color = Kz.PaperDim
        )
        Spacer(Modifier.height(14.dp))
        val tips = listOf(
            KIconKind.Move to "Um dedo orbita. Dois dedos deslocam e a pinça aproxima.",
            KIconKind.Cube to "Troque entre Objeto, Vértice, Aresta e Face para editar a malha.",
            KIconKind.Select to "Toque para selecionar. As ferramentas ficam na base da tela."
        )
        tips.forEach { (icon, text) ->
            Row(
                modifier = Modifier.padding(vertical = 4.dp),
                verticalAlignment = Alignment.Top
            ) {
                Box(
                    modifier = Modifier
                        .size(26.dp)
                        .clip(RoundedCornerShape(8.dp))
                        .background(Kz.PanelHigh)
                        .border(1.dp, Kz.Border, RoundedCornerShape(8.dp)),
                    contentAlignment = Alignment.Center
                ) {
                    KIcon(kind = icon, tint = Kz.Ember, size = 14)
                }
                Spacer(Modifier.width(10.dp))
                Text(
                    text = text,
                    style = MaterialTheme.typography.bodySmall,
                    color = Kz.PaperDim,
                    modifier = Modifier.weight(1f)
                )
            }
        }
        Spacer(Modifier.height(14.dp))
        KzButton(
            text = "Começar a modelar",
            onClick = onStart,
            primary = true,
            icon = KIconKind.Check,
            modifier = Modifier.fillMaxWidth()
        )
    }
}

@Composable
fun AboutDialog(onDismiss: () -> Unit) {
    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = RoundedCornerShape(22.dp),
            color = Kz.Panel,
            border = BorderStroke(1.dp, Kz.Border),
            modifier = Modifier.fillMaxWidth()
        ) {
            Column(
                modifier = Modifier
                    .padding(22.dp)
                    .heightIn(max = 560.dp)
                    .verticalScroll(rememberScrollState())
            ) {
                Text(
                    text = "KIZURI STUDIO",
                    style = MaterialTheme.typography.labelSmall,
                    color = Kz.Ember
                )
                Spacer(Modifier.height(6.dp))
                Text(
                    text = "Caligo Modeler",
                    style = MaterialTheme.typography.displayMedium,
                    fontStyle = FontStyle.Italic,
                    color = Kz.Paper
                )
                Text(
                    text = "Versão 0.1.0-dev · Android",
                    style = MaterialTheme.typography.bodySmall,
                    color = Kz.Muted
                )
                Spacer(Modifier.height(14.dp))
                Text(
                    text = "Modelador 3D poligonal para Android, feito pela Kizuri Studio. Núcleo de malha em C++ com renderização OpenGL ES 3.2, seleção por objeto, vértice, aresta e face, extrusão, bisel, loop cut, modificadores não destrutivos e exportação OBJ, STL e GLB.",
                    style = MaterialTheme.typography.bodySmall,
                    color = Kz.PaperDim
                )
                Spacer(Modifier.height(14.dp))
                KzDivider()
                Spacer(Modifier.height(12.dp))
                SectionLabel("Fontes")
                Spacer(Modifier.height(4.dp))
                Text(
                    text = "Bricolage Grotesque, Instrument Serif e IBM Plex Mono, distribuídas sob a SIL Open Font License 1.1. Os textos completos das licenças acompanham o aplicativo.",
                    style = MaterialTheme.typography.bodySmall,
                    color = Kz.PaperDim
                )
                Spacer(Modifier.height(12.dp))
                SectionLabel("Projeto")
                Spacer(Modifier.height(4.dp))
                Text(
                    text = "Software proprietário da Kizuri Studio. Site: kizuri-studio.me. Este aplicativo não coleta dados pessoais e funciona sem conexão.",
                    style = MaterialTheme.typography.bodySmall,
                    color = Kz.PaperDim
                )
                Spacer(Modifier.height(16.dp))
                KzButton(
                    text = "Fechar",
                    onClick = onDismiss,
                    modifier = Modifier.fillMaxWidth()
                )
            }
        }
    }
}
