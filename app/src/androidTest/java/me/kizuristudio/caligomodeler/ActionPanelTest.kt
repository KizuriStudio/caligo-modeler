package me.kizuristudio.caligomodeler

import androidx.core.content.FileProvider
import androidx.lifecycle.ViewModelProvider
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsFocused
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onAllNodesWithContentDescription
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextClearance
import androidx.compose.ui.test.performTextInput
import androidx.test.ext.junit.runners.AndroidJUnit4
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class ActionPanelTest {
    @get:Rule
    val compose = createAndroidComposeRule<MainActivity>()

    private lateinit var vm: EditorViewModel

    @Before
    fun setUp() {
        vm = ViewModelProvider(compose.activity)[EditorViewModel::class.java]
        compose.activity.runOnUiThread {
            vm.newDocument()
            vm.dismissSnackbar()
        }
        // Finish the real startup overlay using Compose's test clock, not a wall-clock sleep.
        compose.mainClock.advanceTimeBy(3_000)
        compose.waitForIdle()
        compose.waitUntil(timeoutMillis = 20_000) { !vm.update.checking }
        compose.activity.runOnUiThread { vm.dismissSnackbar() }
    }

    @Test
    fun armatureActionsAndFailedImportRemainAccessibleAndRecoverable() {
        compose.onNodeWithText("Criar ação").assertDoesNotExist()
        compose.onNodeWithContentDescription("Reproduzir ação").assertDoesNotExist()
        compose.onNodeWithText("Inserir chave").assertDoesNotExist()

        compose.onNodeWithContentDescription("Adicionar primitiva").performClick()
        compose.onNodeWithText("Armadura").performClick()
        compose.activity.runOnUiThread { vm.dismissSnackbar() }
        compose.onNodeWithText("Criar ação").performScrollTo().performClick()

        compose.onNodeWithContentDescription("Reproduzir ação").assertIsNotEnabled()
        compose.onNodeWithText("Inserir chave").performScrollTo().assertIsNotEnabled()

        val nameField = compose.onNodeWithContentDescription("Nome da nova ação")
        nameField.performTextInput("Walk")
        nameField.assertTextEquals("Walk")
        compose.onNodeWithText("Criar").performScrollTo().performClick()
        val createdArmature = vm.scene.objects[vm.scene.active]
        val createErrorVisible = compose.onAllNodesWithText("Não foi possível criar a ação.")
            .fetchSemanticsNodes().isNotEmpty()
        val emptyNameErrorVisible = compose.onAllNodesWithText("O nome não pode ficar vazio.")
            .fetchSemanticsNodes().isNotEmpty()
        val duplicateErrorVisible = compose.onAllNodesWithText("Já existe uma ação com esse nome nesta armadura.")
            .fetchSemanticsNodes().isNotEmpty()
        val actionFormVisible = compose.onAllNodesWithContentDescription("Nome da nova ação")
            .fetchSemanticsNodes().isNotEmpty()
        assertTrue(
            "active=${vm.scene.active}, isArmature=${createdArmature.isArmature}, " +
                "activeAction=${createdArmature.activeAction}, actions=${createdArmature.actions}, " +
                "createError=$createErrorVisible, emptyNameError=$emptyNameErrorVisible, " +
                "duplicateError=$duplicateErrorVisible, form=$actionFormVisible, snackbar=${vm.snackbar}",
            createdArmature.activeAction in createdArmature.actions.indices
        )
        val createdAction = createdArmature.actions[createdArmature.activeAction]
        assertEquals("Walk", createdAction.name)
        assertEquals(0, createdAction.keyCount)
        compose.onNodeWithText("Ação vazia").performScrollTo().assertExists()
        compose.onNodeWithContentDescription("Reproduzir ação").assertIsEnabled()
        compose.onNodeWithText("Inserir chave").performScrollTo().assertIsNotEnabled()

        compose.onNodeWithText("Criar ação").performScrollTo().performClick()
        nameField.performTextInput("Walk")
        nameField.assertTextEquals("Walk")
        compose.onNodeWithText("Criar").performScrollTo().performClick()
        nameField.assertIsFocused().assertTextEquals("Walk")
        compose.waitUntil(5_000) {
            compose.onAllNodesWithText("Já existe uma ação com esse nome nesta armadura.")
                .fetchSemanticsNodes().isNotEmpty() ||
                compose.onAllNodesWithText("Não foi possível criar a ação.")
                    .fetchSemanticsNodes().isNotEmpty()
        }
        val duplicateErrorVisible = compose.onAllNodesWithText("Já existe uma ação com esse nome nesta armadura.")
            .fetchSemanticsNodes().isNotEmpty()
        val createErrorVisible = compose.onAllNodesWithText("Não foi possível criar a ação.")
            .fetchSemanticsNodes().isNotEmpty()
        assertTrue(
            "duplicateError=$duplicateErrorVisible, createError=$createErrorVisible, " +
                "actions=${vm.scene.objects[vm.scene.active].actions.map { it.name }}, field=Walk, snackbar=${vm.snackbar}",
            duplicateErrorVisible
        )

        nameField.performTextClearance()
        nameField.performTextInput("Run")
        compose.onNodeWithText("Criar").performScrollTo().performClick()
        compose.onNodeWithText("Run · 1–120 · 24.0 FPS").performScrollTo().assertExists()
        compose.onNodeWithText("Run · 1–120 · 24.0 FPS").performClick()
        compose.onNodeWithText("Walk", substring = true).performClick()
        assertEquals("Walk", vm.scene.objects[vm.scene.active].actions[vm.scene.objects[vm.scene.active].activeAction].name)

        compose.onNodeWithText("Adicionar osso").performScrollTo().performClick()
        compose.onNodeWithText("Inserir chave").performScrollTo().assertIsNotEnabled()
        compose.activity.runOnUiThread { vm.selectBone(0) }
        compose.waitForIdle()
        compose.onNodeWithText("Inserir chave").performScrollTo().assertIsEnabled()
        val insertedFrame = vm.scene.objects[vm.scene.active].currentFrame
        compose.onNodeWithText("Inserir chave").performClick()
        compose.onNodeWithText("Chave inserida no quadro $insertedFrame").assertExists()
        assertTrue(vm.scene.objects[vm.scene.active].actions[vm.scene.objects[vm.scene.active].activeAction].keyCount > 0)

        val beforeObjects = vm.scene.objects.map { it.name to it.actions.map { action -> action.name to action.keyCount } }
        val beforeRevision = vm.scene.revision
        val beforeActive = vm.scene.active
        val beforeSelectedBone = vm.scene.selectedBone
        val beforeUndoStack = vm.scene.undoStack
        val beforeDirty = vm.dirty
        val input = File(compose.activity.cacheDir, "update/action-panel-invalid.glb").apply {
            parentFile?.mkdirs()
            writeBytes("not a GLB".toByteArray())
        }
        val uri = FileProvider.getUriForFile(
            compose.activity,
            "${BuildConfig.APPLICATION_ID}.fileprovider",
            input
        )
        try {
            repeat(2) {
                compose.activity.runOnUiThread {
                    vm.dismissSnackbar()
                    vm.importFromUri(uri)
                }
                compose.waitUntil(10_000) {
                    vm.importState == null && vm.snackbar?.startsWith("Importação falhou:") == true
                }
                val error = requireNotNull(vm.snackbar)
                compose.onNodeWithText(error).assertExists().assert(
                    SemanticsMatcher.expectValue(
                        SemanticsProperties.LiveRegion,
                        LiveRegionMode.Assertive
                    )
                )
                assertEquals(beforeObjects, vm.scene.objects.map { it.name to it.actions.map { action -> action.name to action.keyCount } })
                assertEquals(beforeRevision, vm.scene.revision)
                assertEquals(beforeActive, vm.scene.active)
                assertEquals(beforeSelectedBone, vm.scene.selectedBone)
                assertEquals(beforeUndoStack, vm.scene.undoStack)
                assertEquals(beforeDirty, vm.dirty)
            }
        } finally {
            input.delete()
        }

        compose.activity.runOnUiThread { vm.dismissSnackbar() }
        compose.onNodeWithText("Criar ação").performScrollTo().performClick()
        val recoveryNameField = compose.onNodeWithContentDescription("Nome da nova ação")
        recoveryNameField.performTextInput("After error")
        recoveryNameField.assertTextEquals("After error")
        compose.onNodeWithText("Criar").performScrollTo().performClick()
        compose.waitUntil(5_000) {
            vm.scene.objects[vm.scene.active].actions.size == 3 ||
                compose.onAllNodesWithText("Não foi possível criar a ação.").fetchSemanticsNodes().isNotEmpty()
        }
        assertEquals(
            "active=${vm.scene.active}, actions=${vm.scene.objects[vm.scene.active].actions.map { it.name }}, " +
                "form=${compose.onAllNodesWithContentDescription("Nome da nova ação").fetchSemanticsNodes().isNotEmpty()}, " +
                "snackbar=${vm.snackbar}",
            3,
            vm.scene.objects[vm.scene.active].actions.size
        )

        compose.onNodeWithText("Criar ação").performScrollTo().performClick()
        nameField.performTextInput("   ")
        compose.onNodeWithText("Criar").performScrollTo().performClick()
        nameField.assertIsFocused().assertTextEquals("   ")
        compose.waitUntil(5_000) {
            compose.onAllNodesWithText("O nome não pode ficar vazio.")
                .fetchSemanticsNodes().isNotEmpty()
        }
        compose.onNodeWithText("O nome não pode ficar vazio.").assertExists()
    }
}
