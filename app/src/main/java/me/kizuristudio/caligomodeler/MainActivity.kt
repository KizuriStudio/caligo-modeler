package me.kizuristudio.caligomodeler

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.viewModels
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.Surface
import androidx.compose.ui.Modifier

class MainActivity : ComponentActivity() {
    private val vm: EditorViewModel by viewModels()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        vm.updateDensity(resources.displayMetrics.density)
        setContent {
            CaligoTheme {
                Surface(
                    modifier = Modifier.fillMaxSize(),
                    color = Kz.Ink
                ) {
                    EditorScreen(vm = vm)
                }
            }
        }
    }
}
