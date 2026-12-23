package me.kizuristudio.caligomodeler

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog

@Composable
fun ExportPngDialog(vm: EditorViewModel, onDismiss: () -> Unit) {
    var mode by remember { mutableIntStateOf(EXPORT_PNG_2X) }
    var transparent by remember { mutableStateOf(false) }
    var useSceneCamera by remember { mutableStateOf(false) }
    val (width, height) = vm.exportPngDimensions(mode)

    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier.width(440.dp)
        ) {
            Column {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(Kz.InkLift)
                        .padding(horizontal = 12.dp, vertical = 8.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(
                        text = "Exportar PNG",
                        style = MaterialTheme.typography.titleSmall,
                        color = Kz.Paper,
                        modifier = Modifier.weight(1f)
                    )
                    Text(
                        text = "Render limpo",
                        style = MaterialTheme.typography.labelSmall,
                        color = Kz.Ember
                    )
                }
                HDivider()
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .heightIn(max = 240.dp)
                        .verticalScroll(rememberScrollState())
                        .padding(14.dp)
                ) {
                    Text(
                        text = "A imagem é renderizada fora da tela, sem grade, gizmo, marcadores de luz, contornos de seleção ou pontos de edição. Saem apenas as superfícies iluminadas e as luzes visíveis da cena.",
                        style = MaterialTheme.typography.bodySmall,
                        color = Kz.PaperDim
                    )
                    Spacer(Modifier.height(12.dp))

                    FieldLabel("Tamanho")
                    Spacer(Modifier.height(4.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(4.dp)
                    ) {
                        FlatButton(
                            text = "Tela (1x)",
                            onClick = { mode = EXPORT_PNG_SCREEN },
                            active = mode == EXPORT_PNG_SCREEN,
                            modifier = Modifier.weight(1f)
                        )
                        FlatButton(
                            text = "2x",
                            onClick = { mode = EXPORT_PNG_2X },
                            active = mode == EXPORT_PNG_2X,
                            modifier = Modifier.weight(1f)
                        )
                        FlatButton(
                            text = "4K",
                            onClick = { mode = EXPORT_PNG_4K },
                            active = mode == EXPORT_PNG_4K,
                            modifier = Modifier.weight(1f)
                        )
                    }
                    Spacer(Modifier.height(10.dp))

                    FieldLabel("Fundo")
                    Spacer(Modifier.height(4.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(4.dp)
                    ) {
                        FlatButton(
                            text = "Escuro da cena",
                            onClick = { transparent = false },
                            active = !transparent,
                            modifier = Modifier.weight(1f)
                        )
                        FlatButton(
                            text = "Transparente",
                            onClick = { transparent = true },
                            active = transparent,
                            modifier = Modifier.weight(1f)
                        )
                    }
                    Spacer(Modifier.height(10.dp))

                    FieldLabel("Enquadramento")
                    Spacer(Modifier.height(4.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(4.dp)
                    ) {
                        FlatButton(
                            text = "Vista atual",
                            onClick = { useSceneCamera = false },
                            active = !useSceneCamera,
                            modifier = Modifier.weight(1f)
                        )
                        FlatButton(
                            text = "Câmera da cena",
                            onClick = { useSceneCamera = true },
                            active = useSceneCamera,
                            modifier = Modifier.weight(1f)
                        )
                    }
                    Spacer(Modifier.height(12.dp))

                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(Kz.InkLift, FlatShape)
                            .padding(horizontal = 10.dp, vertical = 7.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text(
                            text = "${width}x$height px",
                            style = MaterialTheme.typography.labelMedium.copy(fontFamily = PlexMono),
                            color = Kz.Paper
                        )
                        Spacer(Modifier.weight(1f))
                        Text(
                            text = "Downloads/CaligoModeler",
                            style = MaterialTheme.typography.labelSmall,
                            color = Kz.Muted
                        )
                    }
                    Spacer(Modifier.height(6.dp))
                    Text(
                        text = "O PNG é salvo com o nome do projeto na pasta Downloads/CaligoModeler. Se já existir um arquivo com o mesmo nome, o Android acrescenta um número.",
                        style = MaterialTheme.typography.labelSmall,
                        color = Kz.Muted
                    )
                }
                HDivider()
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(10.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Spacer(Modifier.weight(1f))
                    FlatButton(text = "Cancelar", onClick = onDismiss)
                    Spacer(Modifier.width(6.dp))
                    FlatButton(
                        text = "Exportar PNG",
                        onClick = {
                            vm.exportPng(mode, transparent, useSceneCamera)
                            onDismiss()
                        },
                        primary = true
                    )
                }
            }
        }
    }
}
