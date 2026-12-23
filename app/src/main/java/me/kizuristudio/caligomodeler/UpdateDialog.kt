package me.kizuristudio.caligomodeler

import androidx.compose.foundation.Canvas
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
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import kotlin.math.roundToInt

@Composable
fun UpdateDialog(vm: EditorViewModel, onDismiss: () -> Unit) {
    val state = vm.update
    var phase by remember { mutableFloatStateOf(0f) }
    val busy = state.checking || state.downloading
    LaunchedEffect(busy) {
        if (!busy) {
            phase = 0f
            return@LaunchedEffect
        }
        val start = withFrameNanos { it }
        while (true) {
            val now = withFrameNanos { it }
            val elapsed = (now - start) / 1_000_000_000f
            phase = (elapsed % 1.15f) / 1.15f
        }
    }

    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = FlatShape,
            color = Kz.Panel,
            border = androidx.compose.foundation.BorderStroke(1.dp, Kz.BorderSoft),
            modifier = Modifier.width(430.dp)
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
                        text = "Atualizações",
                        style = MaterialTheme.typography.titleSmall,
                        color = Kz.Paper,
                        modifier = Modifier.weight(1f)
                    )
                    Text(
                        text = "Kizuri Studio",
                        style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
                        color = Kz.Ember
                    )
                }
                HDivider()
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .heightIn(max = 330.dp)
                        .verticalScroll(rememberScrollState())
                        .padding(14.dp)
                ) {
                    Text(
                        text = "Versão instalada",
                        style = MaterialTheme.typography.labelSmall,
                        color = Kz.Muted
                    )
                    Spacer(Modifier.height(2.dp))
                    Text(
                        text = "Caligo Modeler ${BuildConfig.VERSION_NAME} (${BuildConfig.VERSION_CODE})",
                        style = MaterialTheme.typography.titleMedium.copy(fontFamily = PlexMono),
                        color = Kz.Paper
                    )
                    Spacer(Modifier.height(10.dp))

                    val info = state.available
                    if (state.checking) {
                        Text(
                            text = "Verificando atualizações no canal oficial...",
                            style = MaterialTheme.typography.bodySmall,
                            color = Kz.PaperDim
                        )
                        Spacer(Modifier.height(8.dp))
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
                    } else if (info != null) {
                        Text(
                            text = "Nova versão ${info.versionName} disponível",
                            style = MaterialTheme.typography.titleSmall.copy(fontWeight = FontWeight.SemiBold),
                            color = Kz.Ember
                        )
                        if (info.notes.isNotEmpty()) {
                            Spacer(Modifier.height(8.dp))
                            Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                                info.notes.forEach { line ->
                                    Row(modifier = Modifier.fillMaxWidth()) {
                                        Text(
                                            text = "•",
                                            style = MaterialTheme.typography.bodySmall,
                                            color = Kz.Ember,
                                            modifier = Modifier.width(14.dp)
                                        )
                                        Text(
                                            text = line,
                                            style = MaterialTheme.typography.bodySmall,
                                            color = Kz.PaperDim,
                                            modifier = Modifier.weight(1f)
                                        )
                                    }
                                }
                            }
                        }
                        Spacer(Modifier.height(10.dp))
                        if (BuildConfig.DEBUG) {
                            Text(
                                text = "Esta é uma versão de desenvolvimento. Se o Android recusar a instalação por assinatura diferente, desinstale a versão de desenvolvimento antes. Seus arquivos exportados em Downloads/CaligoModeler não são apagados.",
                                style = MaterialTheme.typography.labelSmall,
                                color = Kz.Muted
                            )
                            Spacer(Modifier.height(8.dp))
                        }
                        if (state.downloading) {
                            val p = state.progress
                            Text(
                                text = if (p >= 0f) "Baixando... ${(p * 100f).roundToInt()}%" else "Baixando...",
                                style = MaterialTheme.typography.bodySmall.copy(fontFamily = PlexMono),
                                color = Kz.PaperDim
                            )
                            Spacer(Modifier.height(6.dp))
                            Canvas(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .height(4.dp)
                            ) {
                                drawRect(color = Kz.BorderStrong)
                                if (p >= 0f) {
                                    drawRect(
                                        color = Kz.Ember,
                                        topLeft = Offset.Zero,
                                        size = Size(size.width * p.coerceIn(0f, 1f), size.height)
                                    )
                                } else {
                                    val segment = size.width * 0.34f
                                    val x = (size.width - segment) * phase
                                    drawRect(
                                        color = Kz.Ember,
                                        topLeft = Offset(x, 0f),
                                        size = Size(segment, size.height)
                                    )
                                }
                            }
                        } else {
                            FlatButton(
                                text = if (state.progress >= 1f) "Instalar novamente" else "Baixar e instalar",
                                onClick = { vm.downloadAndInstallUpdate() },
                                primary = true,
                                modifier = Modifier.fillMaxWidth()
                            )
                        }
                        Spacer(Modifier.height(6.dp))
                        Text(
                            text = "O download é verificado por SHA-256 e o Android pede confirmação antes de instalar. Projetos salvos e autosave são mantidos.",
                            style = MaterialTheme.typography.labelSmall,
                            color = Kz.Muted
                        )
                    } else if (state.error != null) {
                        Text(
                            text = state.error,
                            style = MaterialTheme.typography.bodySmall,
                            color = Kz.Danger
                        )
                    } else if (state.checked) {
                        Text(
                            text = state.status.ifEmpty { "Você está na versão mais recente" },
                            style = MaterialTheme.typography.bodySmall,
                            color = Kz.PaperDim
                        )
                    } else {
                        Text(
                            text = "Toque em Verificar para consultar o canal oficial de releases da Kizuri Studio.",
                            style = MaterialTheme.typography.bodySmall,
                            color = Kz.PaperDim
                        )
                    }

                    if (state.error != null && info != null) {
                        Spacer(Modifier.height(8.dp))
                        Text(
                            text = state.error,
                            style = MaterialTheme.typography.bodySmall,
                            color = Kz.Danger
                        )
                    }
                    if (state.status.isNotEmpty() && !state.checking) {
                        Spacer(Modifier.height(8.dp))
                        Text(
                            text = state.status,
                            style = MaterialTheme.typography.labelSmall.copy(fontFamily = PlexMono),
                            color = Kz.Muted
                        )
                    }
                }
                HDivider()
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(10.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    FlatButton(
                        text = "Verificar",
                        onClick = { vm.checkForUpdates(false) },
                        enabled = !state.checking && !state.downloading
                    )
                    Spacer(Modifier.weight(1f))
                    FlatButton(text = "Fechar", onClick = onDismiss)
                }
            }
        }
    }
}
