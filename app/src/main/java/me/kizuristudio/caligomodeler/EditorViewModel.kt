package me.kizuristudio.caligomodeler

import android.app.ActivityManager
import android.app.Application
import android.content.ContentValues
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.os.Handler
import android.view.Choreographer
import android.os.Looper
import android.view.MotionEvent
import android.provider.MediaStore
import android.provider.OpenableColumns
import android.provider.Settings
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.content.FileProvider
import androidx.lifecycle.AndroidViewModel
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import java.nio.ByteBuffer
import java.security.MessageDigest
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.sin
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.roundToInt

class EditorViewModel(application: Application) : AndroidViewModel(application) {

    private var handle: Long = NativeBridge.create()

    var scene by mutableStateOf(SceneUi())
        private set
    var tool by mutableIntStateOf(TOOL_SELECT)
        private set
    var sculptMode by mutableStateOf(false)
        private set
    var sculptBrush by mutableIntStateOf(SCULPT_DRAW)
        private set
    var sculptRadiusDp by mutableFloatStateOf(36f)
        private set
    var sculptStrength by mutableFloatStateOf(0.5f)
        private set
    var sculptSubtract by mutableStateOf(false)
        private set
    var sculptSymmetryX by mutableStateOf(true)
        private set
    var sculptSymmetryY by mutableStateOf(false)
        private set
    var sculptSymmetryZ by mutableStateOf(false)
        private set
    var sculptDyntopo by mutableStateOf(false)
        private set
    var sculptDyntopoDetail by mutableFloatStateOf(0.5f)
        private set
    var multiresLevel by mutableIntStateOf(0)
        private set
    var multiresLevels by mutableIntStateOf(0)
        private set
    var sculptRemeshResolution by mutableIntStateOf(64)
        private set
    var axis by mutableIntStateOf(0)
        private set
    var marqueeArmed by mutableStateOf(false)
        private set
    var loopArmed by mutableStateOf(false)
        private set
    var bisectArmed by mutableStateOf(false)
        private set
    var knifeArmed by mutableStateOf(false)
        private set
    var cursorPickArmed by mutableStateOf(false)
        private set
    var bisectFill by mutableStateOf(true)
        private set
    var bisectKeepSide by mutableIntStateOf(0)
        private set
    var isTransforming by mutableStateOf(false)
        private set
    var activeDragAxis by mutableIntStateOf(-1)
        private set
    var loopT by mutableFloatStateOf(0.5f)
        private set
    var framePacket by mutableStateOf(RenderPacket())
        private set
    var viewMode by mutableIntStateOf(1)
        private set
    var snackbar by mutableStateOf<String?>(null)
        private set
    var projects by mutableStateOf<List<ProjectInfo>>(emptyList())
        private set
    var currentFile by mutableStateOf<String?>(null)
        private set
    var viewportW = 0
        private set
    var viewportH = 0
        private set
    var density = 3f
        private set
    var ortho by mutableStateOf(false)
        private set
    var viewLabel by mutableStateOf("Perspectiva")
        private set
    var recentColors by mutableStateOf(DEFAULT_RECENT_COLORS)
        private set
    var selectionOp by mutableIntStateOf(0)
        private set
    var snapEnabled by mutableStateOf(false)
        private set
    var liveTransform by mutableStateOf<String?>(null)
        private set
    var dirty by mutableStateOf(false)

    var animationPlaying by mutableStateOf(false)
        private set
    var proportionalEnabled by mutableStateOf(false)
        private set
    var proportionalRadius by mutableFloatStateOf(1.0f)
        private set
    var showGrid by mutableStateOf(true)
        private set
    var showAxes by mutableStateOf(true)
        private set
    var showGizmo by mutableStateOf(true)
        private set
    var showStats by mutableStateOf(true)
        private set
    var showLightMarkers by mutableStateOf(true)
        private set
    var showCameraMarker by mutableStateOf(true)
        private set
    var revision by mutableIntStateOf(0)
        private set
    var importState by mutableStateOf<String?>(null)
    var exportState by mutableStateOf<String?>(null)
        private set
    var heavyScene by mutableStateOf(false)
        private set
    var pendingSculptConfirm by mutableIntStateOf(0)
        private set
    var sculptConfirmText by mutableStateOf("")
        private set
    var update by mutableStateOf(UpdateUi())
        private set
    var uvEditorData by mutableStateOf<UvEditorData?>(null)
        private set
    var uvEditorVisible by mutableStateOf(false)
        private set
    var uvSelectMode by mutableIntStateOf(0)
        private set
    var paintMode by mutableStateOf(false)
        private set
    var paintDomain by mutableIntStateOf(0)
        private set
    var paintTool by mutableIntStateOf(PAINT_BRUSH)
        private set
    var paintRadiusDp by mutableFloatStateOf(28f)
        private set
    var paintStrength by mutableFloatStateOf(0.8f)
        private set
    var paintHardness by mutableFloatStateOf(0.5f)
        private set
    var paintMask by mutableStateOf(false)
        private set
    var paintColorHex by mutableStateOf("#FF8C1A")
        private set
    var paintSourceImage by mutableIntStateOf(-1)
        private set
    var paintProjectScale by mutableFloatStateOf(1f)
        private set

    private var geometryVersion = 0
    private var overlayVersion = 0
    private var objectMatrices = FloatArray(0)
    private var stylusPressure = 1f
    private var stylusTiltX = 0f
    private var stylusTiltY = 0f
    private var surfaceVerts: ByteBuffer = EMPTY_BUFFER
    private var surfaceIndices: ByteBuffer = EMPTY_BUFFER
    private var surfaceGroups: ByteBuffer = EMPTY_BUFFER
    private var sculptMeta: ByteBuffer = EMPTY_BUFFER
    private var sculptData: ByteBuffer = EMPTY_BUFFER
    private var sculptVersion = 0
    private var imageVersion = 0L
    private var imageCount = 0
    private var lines: ByteBuffer = EMPTY_BUFFER
    private var points: ByteBuffer = EMPTY_BUFFER
    private var overlayLines: ByteBuffer = EMPTY_BUFFER
    private var boneVertices: ByteBuffer = EMPTY_BUFFER
    private var startupMessage: String? = null
    private var importRunning = false
    private var exportRunning = false
    private var pendingViewportW = 0
    private var pendingViewportH = 0
    private var attachedRenderer: CaligoRenderer? = null
    private var viewM = RenderPacket.identityMatrix()
    private var projM = RenderPacket.identityMatrix()
    private var pivotA = floatArrayOf(0f, 0f, 0f, 0f)
    private var cameraDistance = 4f
    private var dragKind = 0
    private var dragAxis = 0
    private var sculptStroke = false
    private var sculptFrameScheduled = false
    private var pendingSculptDirty = false
    private var pendingSculptX = 0f
    private var pendingSculptY = 0f
    private var paintStroke = false
    private var paintFrameScheduled = false
    private var pendingPaintDirty = false
    private var pendingPaintX = 0f
    private var pendingPaintY = 0f
    private var cameraFrameScheduled = false
    private var pendingCameraWork = false
    private var transformFrameScheduled = false
    private var pendingTransformVisual = false
    private var memoryBudget = 0L
    private var savedRevision = 0
    private val autosaveHandler = Handler(Looper.getMainLooper())
    private val autosaveTask = Runnable { writeAutosave() }

    init {
        applyMemoryBudget()
        val auto = autosaveFile()
        if (auto.exists() && auto.length() > 0L) {
            if (memoryBudget > 0 && auto.length() > memoryBudget / 2) {
                // An autosave larger than half the device budget would risk failing on open.
                auto.delete()
                startupMessage = "O autosave anterior era grande demais e foi descartado"
            } else {
                val loaded = try {
                    NativeBridge.loadProject(handle, auto.absolutePath)
                } catch (e: Throwable) {
                    false
                }
                if (loaded) {
                    currentFile = null
                    savedRevision = -1
                } else {
                    auto.delete()
                }
            }
        }
        refresh()
        refreshProjects()
        if (dirty) startupMessage = "Sessão anterior recuperada do autosave"
    }

    private fun applyMemoryBudget() {
        try {
            val am = getApplication<Application>().getSystemService(ActivityManager::class.java)
            val info = ActivityManager.MemoryInfo()
            am.getMemoryInfo(info)
            if (info.totalMem > 0L) {
                // The core uses this only to fail cleanly with a readable message instead of
                // hitting the allocator limit in the middle of an operation.
                memoryBudget = (info.totalMem * 0.35).toLong().coerceAtLeast(128L * 1024L * 1024L)
                NativeBridge.setMemoryBudget(handle, memoryBudget)
            }
        } catch (e: Throwable) {
            memoryBudget = 0L
        }
    }

    fun consumeStartupMessage(): String? {
        val message = startupMessage
        startupMessage = null
        return message
    }

    override fun onCleared() {
        autosaveHandler.removeCallbacks(autosaveTask)
        if (handle != 0L) {
            // While a background import is running the native document belongs to that thread.
            if (!importRunning && !exportRunning) {
                if (dirty && !heavyScene) {
                    try {
                        NativeBridge.saveProject(handle, autosaveFile().absolutePath)
                    } catch (e: Throwable) {
                        // Closing must never crash because autosave failed.
                    }
                }
                NativeBridge.destroy(handle)
                handle = 0L
            }
        }
        super.onCleared()
    }

    fun updateDensity(value: Float) {
        density = value
    }

    // ---- Render packet -----------------------------------------------------

    private fun rebuildGeometry() {
        val buffers = try {
            NativeBridge.buildRenderBuffers(handle)
        } catch (e: Throwable) {
            null
        }
        if (buffers != null && buffers.size >= 7) {
            surfaceVerts = buffers[0] ?: EMPTY_BUFFER
            surfaceIndices = buffers[1] ?: EMPTY_BUFFER
            lines = buffers[2] ?: EMPTY_BUFFER
            points = buffers[3] ?: EMPTY_BUFFER
            overlayLines = buffers[4] ?: EMPTY_BUFFER
            surfaceGroups = buffers[5] ?: EMPTY_BUFFER
            boneVertices = buffers[6] ?: EMPTY_BUFFER
        } else {
            surfaceVerts = EMPTY_BUFFER
            surfaceIndices = EMPTY_BUFFER
            surfaceGroups = EMPTY_BUFFER
            lines = EMPTY_BUFFER
            points = EMPTY_BUFFER
            overlayLines = EMPTY_BUFFER
            boneVertices = EMPTY_BUFFER
            showMessage("Memória insuficiente para exibir a cena inteira")
        }
        sculptMeta = EMPTY_BUFFER
        sculptData = EMPTY_BUFFER
        imageVersion = try {
            NativeBridge.getImageSignature(handle)
        } catch (e: Throwable) {
            0L
        }
        imageCount = try {
            NativeBridge.getImageCount(handle)
        } catch (e: Throwable) {
            0
        }
        geometryVersion++
    }

    private fun rebuildOverlays() {
        val buffers = try {
            NativeBridge.buildOverlayBuffers(handle)
        } catch (e: Throwable) {
            null
        }
        if (buffers != null && buffers.size >= 4) {
            lines = buffers[0] ?: EMPTY_BUFFER
            points = buffers[1] ?: EMPTY_BUFFER
            overlayLines = buffers[2] ?: EMPTY_BUFFER
            boneVertices = buffers[3] ?: EMPTY_BUFFER
        } else {
            lines = EMPTY_BUFFER
            points = EMPTY_BUFFER
            overlayLines = EMPTY_BUFFER
            boneVertices = EMPTY_BUFFER
        }
        overlayVersion++
    }

    private fun rebuildView(refreshMatrices: Boolean = true) {
        viewM = NativeBridge.getViewMatrix(handle)
        projM = NativeBridge.getProjectionMatrix(handle)
        pivotA = NativeBridge.getPivot(handle)
        val info = NativeBridge.getCameraInfo(handle)
        cameraDistance = info[3]
        if (info.size > 4) ortho = info[4] > 0.5f
        publish(refreshMatrices)
    }

    private fun refreshObjectMatrices() {
        objectMatrices = try {
            NativeBridge.getObjectMatrices(handle) ?: FloatArray(0)
        } catch (e: Throwable) {
            FloatArray(0)
        }
    }

    private fun publish(refreshMatrices: Boolean = true) {
        if (refreshMatrices) refreshObjectMatrices()
        framePacket = RenderPacket(
            geometryVersion = geometryVersion,
            sculptVersion = sculptVersion,
            surfaceVerts = surfaceVerts,
            surfaceIndices = surfaceIndices,
            surfaceGroups = surfaceGroups,
            objectMatrices = objectMatrices,
            overlayVersion = overlayVersion,
            sculptMeta = sculptMeta,
            sculptData = sculptData,
            lines = lines,
            points = points,
            overlay = overlayLines,
            bones = boneVertices,
            imageVersion = imageVersion,
            imageCount = imageCount,
            imageBytesProvider = { idx ->
                if (handle != 0L) NativeBridge.getImageBytes(handle, idx) else null
            },
            imageMimeProvider = { idx ->
                if (handle != 0L) NativeBridge.getImageMime(handle, idx) else null
            },
            viewMode = viewMode,
            lights = scene.lights,
            view = viewM,
            proj = projM,
            pivot = pivotA,
            cameraDistance = cameraDistance,
            showGrid = showGrid,
            showAxes = showAxes,
            showGizmo = showGizmo,
            showStats = showStats,
            showLightMarkers = showLightMarkers,
            showCameraMarker = showCameraMarker,
            tool = tool,
            axis = axis,
            selectionMode = scene.mode,
            highlightAxis = activeDragAxis
        )
        // RENDERMODE_WHEN_DIRTY means every state change must wake the GL thread.
        // The Compose effect is only a backup for cases where the view is recreated.
        attachedRenderer?.onRenderRequested?.invoke()
    }

    private fun refreshSceneOnly(updateUv: Boolean = true): SceneUi {
        val parsed = parseSceneJson(NativeBridge.getSceneJson(handle))
        scene = parsed
        if (parsed.sculpt != sculptMode) {
            sculptMode = parsed.sculpt
            if (!parsed.sculpt) sculptStroke = false
        }
        if (parsed.paintMode != paintMode) {
            paintMode = parsed.paintMode
            if (!parsed.paintMode) paintStroke = false
        }
        paintDomain = parsed.paintDomain
        multiresLevel = parsed.multiresLevel
        multiresLevels = parsed.multiresLevels
        revision = scene.revision
        val nowDirty = revision != savedRevision
        dirty = nowDirty
        heavyScene = memoryBudget > 0 && scene.stats.mem > memoryBudget * 7 / 10
        autosaveHandler.removeCallbacks(autosaveTask)
        if (nowDirty && !heavyScene) autosaveHandler.postDelayed(autosaveTask, 1500)
        if (updateUv) refreshUvEditor()
        return parsed
    }

    private fun refreshUvEditor() {
        uvEditorData = if (uvEditorVisible && handle != 0L) {
            try {
                parseUvEditorData(NativeBridge.getUVEditorData(handle))
            } catch (e: Throwable) {
                null
            }
        } else {
            null
        }
    }

    private fun autosaveFile(): File = File(getApplication<Application>().filesDir, "autosave.caligo")

    private fun writeAutosave() {
        if (!dirty || handle == 0L || heavyScene || importRunning || exportRunning) return
        try {
            NativeBridge.saveProject(handle, autosaveFile().absolutePath)
        } catch (e: Throwable) {
            // Autosave is best effort; keep editing even if the write fails.
        }
    }

    private fun clearAutosave() {
        autosaveHandler.removeCallbacks(autosaveTask)
        val auto = autosaveFile()
        if (auto.exists()) auto.delete()
    }

    private fun markSaved() {
        savedRevision = revision
        dirty = false
        clearAutosave()
    }

    private fun refresh() {
        rebuildGeometry()
        refreshSceneOnly()
        rebuildView(refreshMatrices = false)
    }

    // Property edits must not rebuild mesh buffers. Most of the editor state is
    // consumed directly by the renderer from the next packet.
    private fun refreshStateOnly() {
        refreshSceneOnly(updateUv = false)
        publish()
    }

    private fun refreshOverlayOnly() {
        refreshSceneOnly(updateUv = false)
        rebuildOverlays()
        publish(refreshMatrices = false)
    }

    private fun refreshGeometryOnly() {
        rebuildGeometry()
        refreshSceneOnly()
        publish()
    }

    private fun refreshTransformOnly() {
        refreshSceneOnly()
        rebuildView()
    }

    fun showMessage(text: String) {
        snackbar = text
    }

    fun dismissSnackbar() {
        snackbar = null
    }

    // ---- Viewport capture --------------------------------------------------

    fun attachRenderer(renderer: CaligoRenderer) {
        attachedRenderer = renderer
    }

    fun detachRenderer(renderer: CaligoRenderer) {
        if (attachedRenderer === renderer) attachedRenderer = null
    }

    fun exportPngDimensions(mode: Int): Pair<Int, Int> {
        val baseW = viewportW.coerceAtLeast(1)
        val baseH = viewportH.coerceAtLeast(1)
        val longest = max(baseW, baseH).toFloat()
        val factor = when (mode) {
            EXPORT_PNG_SCREEN -> 1f
            EXPORT_PNG_2X -> minOf(2f, 3840f / longest)
            else -> minOf(3840f / longest, 8f)
        }
        val w = (baseW * factor).roundToInt().coerceIn(1, 3840)
        val h = (baseH * factor).roundToInt().coerceIn(1, 3840)
        return w to h
    }

    fun exportPng(mode: Int, transparent: Boolean, useSceneCamera: Boolean) {
        val renderer = attachedRenderer
        if (renderer == null) {
            showMessage("Viewport ainda não está pronto")
            return
        }
        val (width, height) = exportPngDimensions(mode)
        val view: FloatArray?
        val proj: FloatArray?
        if (useSceneCamera) {
            val aspect = width.toFloat() / height.coerceAtLeast(1).toFloat()
            view = NativeBridge.getSceneCameraView(handle)
            proj = NativeBridge.getSceneCameraProjection(handle, aspect)
        } else {
            view = null
            proj = null
        }
        renderer.onExportFinished = { bitmap, error ->
            if (bitmap != null) {
                saveRenderedPng(bitmap)
            } else {
                showMessage("Falha ao exportar imagem: ${error ?: "erro desconhecido"}")
            }
        }
        showMessage("Renderizando PNG em ${width}x$height...")
        renderer.requestExport(
            ExportRequest(
                width = width,
                height = height,
                transparent = transparent,
                view = view,
                proj = proj
            )
        )
    }

    private fun saveRenderedPng(bitmap: Bitmap) {
        val app = getApplication<Application>()
        val tmp = File(app.cacheDir, "caligo_view_${System.currentTimeMillis()}.png")
        val message = try {
            tmp.outputStream().use { out ->
                if (!bitmap.compress(Bitmap.CompressFormat.PNG, 100, out)) {
                    throw IllegalStateException("falha ao codificar PNG")
                }
            }
            val baseName = sanitizeName(scene.name).ifEmpty { "render" }
            val display = "$baseName.png"
            publishDownload(tmp, display, "image/png")
        } catch (e: Exception) {
            "Falha ao exportar imagem: ${e.message ?: "erro desconhecido"}"
        } finally {
            tmp.delete()
        }
        showMessage(message)
    }

    // ---- Viewport ----------------------------------------------------------

    fun setViewport(width: Int, height: Int) {
        if (width <= 1 || height <= 1) return
        viewportW = width
        viewportH = height
        if (importRunning) {
            pendingViewportW = width
            pendingViewportH = height
            return
        }
        NativeBridge.setViewport(handle, width, height)
        rebuildView()
    }

    // ---- Camera ------------------------------------------------------------

    fun orbit(dx: Float, dy: Float) {
        NativeBridge.orbit(handle, dx, dy)
        viewLabel = "Livre"
        scheduleCameraPublish()
    }

    fun pan(dx: Float, dy: Float) {
        NativeBridge.pan(handle, dx, dy)
        scheduleCameraPublish()
    }

    fun zoom(factor: Float) {
        NativeBridge.zoom(handle, factor)
        scheduleCameraPublish()
    }

    private fun scheduleCameraPublish() {
        pendingCameraWork = true
        if (cameraFrameScheduled) return
        cameraFrameScheduled = true
        Choreographer.getInstance().postFrameCallback {
            cameraFrameScheduled = false
            if (!pendingCameraWork) return@postFrameCallback
            pendingCameraWork = false
            rebuildView(refreshMatrices = false)
        }
    }

    private fun scheduleTransformPublish() {
        pendingTransformVisual = true
        if (transformFrameScheduled) return
        transformFrameScheduled = true
        Choreographer.getInstance().postFrameCallback {
            transformFrameScheduled = false
            if (!pendingTransformVisual) return@postFrameCallback
            pendingTransformVisual = false
            if (scene.mode == MODE_OBJECT && !sculptMode && !paintMode) {
                rebuildView()
            } else {
                rebuildGeometry()
                rebuildView()
            }
        }
    }

    fun setPreset(preset: Int) {
        NativeBridge.setCameraPreset(handle, preset)
        viewLabel = when (preset) {
            1 -> "Topo"
            2 -> "Frente"
            3 -> "Lado direito"
            4 -> "Costas"
            5 -> "Lado esquerdo"
            6 -> "Base"
            else -> "Perspectiva"
        }
        rebuildView(refreshMatrices = false)
    }

    fun snapView(axis: Int, sign: Int) {
        NativeBridge.snapView(handle, axis, sign)
        viewLabel = when (axis) {
            0 -> if (sign >= 0) "Lado direito" else "Lado esquerdo"
            1 -> if (sign >= 0) "Topo" else "Base"
            else -> if (sign >= 0) "Frente" else "Costas"
        }
        rebuildView(refreshMatrices = false)
    }

    fun applyOrtho(value: Boolean) {
        NativeBridge.setOrtho(handle, value)
        rebuildView(refreshMatrices = false)
    }

    fun toggleOrtho() {
        applyOrtho(!ortho)
    }

    fun frameAll() {
        NativeBridge.frameAll(handle)
        rebuildView()
    }

    fun frameSelection() {
        NativeBridge.frameSelection(handle)
        rebuildView()
    }

    fun copyViewToSceneCamera() {
        NativeBridge.copyViewToSceneCamera(handle)
        refresh()
        showMessage("Vista atual salva como câmera da cena")
    }

    fun useSceneCamera() {
        NativeBridge.useSceneCamera(handle)
        viewLabel = "Câmera da cena"
        rebuildView()
    }

    fun applySceneCamera(
        fov: Float,
        ortho: Boolean,
        distance: Float? = null,
        yaw: Float? = null,
        pitch: Float? = null
    ) {
        val c = scene.sceneCamera
        NativeBridge.setSceneCamera(
            handle,
            c.target[0], c.target[1], c.target[2],
            yaw ?: c.yaw,
            pitch ?: c.pitch,
            (distance ?: c.distance).coerceIn(0.2f, 200f),
            fov.coerceIn(15f, 110f),
            ortho
        )
        rebuildView()
        refreshSceneOnly()
    }

    // ---- Tool and mode -----------------------------------------------------

    fun chooseTool(value: Int) {
        if (tool == value) return
        tool = value
        if (value != TOOL_SELECT) {
            marqueeArmed = false
            bisectArmed = false
            knifeArmed = false
            cursorPickArmed = false
            NativeBridge.knifeCancel(handle)
        }
        publish()
    }

    fun chooseAxis(value: Int) {
        axis = value
        publish()
    }

    private fun disarmPrecisionModes(except: Int) {
        if (except != 1) marqueeArmed = false
        if (except != 2) loopArmed = false
        if (except != 3) bisectArmed = false
        if (except != 4) cursorPickArmed = false
        if (except != 5) {
            if (knifeArmed) NativeBridge.knifeCancel(handle)
            knifeArmed = false
        }
    }

    fun toggleMarquee() {
        if (!marqueeArmed) {
            tool = TOOL_SELECT
            disarmPrecisionModes(1)
        }
        marqueeArmed = !marqueeArmed
        publish()
    }

    fun toggleLoop() {
        if (!loopArmed) {
            tool = TOOL_SELECT
            disarmPrecisionModes(2)
            loopT = 0.5f
        }
        loopArmed = !loopArmed
        publish()
    }

    fun toggleBisect() {
        if (!bisectArmed) {
            tool = TOOL_SELECT
            disarmPrecisionModes(3)
        }
        bisectArmed = !bisectArmed
        publish()
    }

    fun armBisect() {
        if (!bisectArmed) toggleBisect()
    }

    fun bisect(x0: Float, y0: Float, x1: Float, y1: Float) {
        val ok = NativeBridge.bisectScreenEx(handle, x0, y0, x1, y1, bisectFill, bisectKeepSide)
        if (ok) {
            bisectArmed = false
            refresh()
            showMessage("Malha cortada")
        } else {
            showMessage("Trace uma linha sobre o objeto ativo")
        }
    }

    fun toggleBisectFill() {
        bisectFill = !bisectFill
        showMessage(if (bisectFill) "Bisect preenche o corte" else "Bisect deixa o corte aberto")
    }

    fun chooseBisectKeepSide(side: Int) {
        bisectKeepSide = side.coerceIn(0, 2)
        val label = listOf("ambos os lados", "lado positivo", "lado negativo")[bisectKeepSide]
        showMessage("Bisect mantém: $label")
    }

    fun cycleBisectKeepSide() {
        chooseBisectKeepSide((bisectKeepSide + 1) % 3)
    }

    fun updateLoopT(value: Float) {
        loopT = value.coerceIn(0.08f, 0.92f)
    }

    fun setMode(mode: Int) {
        if (scene.mode == mode && !sculptMode && !paintMode) return
        val enteringMeshEdit = scene.mode == MODE_OBJECT && mode in MODE_VERTEX..MODE_FACE
        if (paintMode) {
            endPaint(true)
            NativeBridge.setPaintMode(handle, false)
            paintMode = false
        }
        if (sculptMode) {
            endSculpt(true)
            NativeBridge.setSculptMode(handle, false)
            sculptMode = false
        }
        loopArmed = false
        marqueeArmed = false
        bisectArmed = false
        cursorPickArmed = false
        if (knifeArmed) NativeBridge.knifeCancel(handle)
        knifeArmed = false
        NativeBridge.setSelectionMode(handle, mode)
        if (enteringMeshEdit) NativeBridge.selectAll(handle)
        refresh()
    }

    // ---- Sculpting ---------------------------------------------------------

    fun changeSculptMode(on: Boolean) {
        if (sculptMode == on) return
        if (!on) endSculpt(true)
        if (on && paintMode) {
            endPaint(true)
            NativeBridge.setPaintMode(handle, false)
            paintMode = false
        }
        NativeBridge.setSculptMode(handle, on)
        sculptMode = on
        sculptStroke = false
        if (on) {
            tool = TOOL_SELECT
            marqueeArmed = false
            loopArmed = false
            bisectArmed = false
            cursorPickArmed = false
            if (knifeArmed) NativeBridge.knifeCancel(handle)
            knifeArmed = false
        }
        refresh()
        publish()
        showMessage(if (on) "Esculpir: arraste na malha e use o painel Escultura" else "Modo Esculpir desligado")
    }

    fun toggleSculptMode() {
        changeSculptMode(!sculptMode)
    }

    fun chooseSculptBrush(value: Int) {
        sculptBrush = value.coerceIn(0, SCULPT_BRUSH_NAMES.size - 1)
    }

    fun changeSculptRadiusDp(value: Float) {
        sculptRadiusDp = value.coerceIn(6f, 180f)
    }

    fun changeSculptStrength(value: Float) {
        sculptStrength = value.coerceIn(0.02f, 1f)
    }

    fun changeSculptSubtract(value: Boolean) {
        sculptSubtract = value
    }

    fun changeSculptSymmetryX(value: Boolean) {
        sculptSymmetryX = value
    }

    fun changeSculptSymmetryY(value: Boolean) {
        sculptSymmetryY = value
    }

    fun changeSculptSymmetryZ(value: Boolean) {
        sculptSymmetryZ = value
    }

    private fun symmetryMask(): Int {
        var mask = 0
        if (sculptSymmetryX) mask = mask or 1
        if (sculptSymmetryY) mask = mask or 2
        if (sculptSymmetryZ) mask = mask or 4
        return mask
    }

    fun changeSculptDyntopo(enabled: Boolean) {
        sculptDyntopo = enabled
        NativeBridge.sculptSetDynamicTopology(handle, enabled, sculptDyntopoDetail)
    }

    fun changeSculptDyntopoDetail(value: Float) {
        sculptDyntopoDetail = value.coerceIn(0f, 1f)
        if (sculptDyntopo) {
            NativeBridge.sculptSetDynamicTopology(handle, true, sculptDyntopoDetail)
        }
    }

    fun sculptInvertMask() {
        if (NativeBridge.sculptInvertMask(handle)) {
            refresh()
            showMessage("Máscara invertida")
        } else {
            showMessage("Nada para inverter na máscara")
        }
    }

    fun sculptClearMask() {
        if (NativeBridge.sculptClearMask(handle)) {
            refresh()
            showMessage("Máscara limpa")
        } else {
            showMessage("A máscara já está vazia")
        }
    }

    fun sculptMultiresSubdivide() {
        val ok = try {
            NativeBridge.sculptMultiresSubdivide(handle)
        } catch (e: Throwable) {
            false
        }
        if (ok) {
            refresh()
            showMessage("Multirresolução: nível ${scene.multiresLevel}")
        } else {
            val error = try { NativeBridge.getLastError(handle) } catch (e: Throwable) { "" }
            showMessage(error.ifEmpty { "Não foi possível subdividir" })
        }
    }

    fun sculptMultiresStep(delta: Int) {
        if (NativeBridge.sculptMultiresStep(handle, delta)) {
            refresh()
            showMessage("Multirresolução: nível ${scene.multiresLevel}")
        }
    }

    fun updateStylus(event: MotionEvent) {
        val pressure = event.pressure
        stylusPressure = if (pressure > 0.01f) pressure.coerceIn(0.05f, 1f) else 1f
        val tiltRad = event.getAxisValue(MotionEvent.AXIS_TILT)
        val orientation = event.getAxisValue(MotionEvent.AXIS_ORIENTATION)
        val normalized = (tiltRad / (Math.PI.toFloat() * 0.5f)).coerceIn(0f, 1f)
        stylusTiltX = (cos(orientation.toDouble()) * normalized).toFloat()
        stylusTiltY = (sin(orientation.toDouble()) * normalized).toFloat()
    }

    fun changeSculptRemeshResolution(value: Int) {
        sculptRemeshResolution = value.coerceIn(16, 144)
    }

    private fun applySculptFrame() {
        val update = try {
            NativeBridge.buildSculptUpdate(handle)
        } catch (e: Throwable) {
            null
        }
        if (update != null && update.size >= 3) {
            // Fast path: upload only the dirty vertex ranges instead of rebuilding the surface.
            sculptMeta = update[0] ?: EMPTY_BUFFER
            sculptData = update[1] ?: EMPTY_BUFFER
            overlayLines = update[2] ?: EMPTY_BUFFER
            sculptVersion++
            publish()
        } else {
            rebuildGeometry()
            rebuildView()
        }
    }

    fun beginSculpt(x: Float, y: Float): Boolean {
        if (!sculptMode || scene.active < 0) return false
        val ok = NativeBridge.sculptBegin(
            handle, x, y, sculptBrush, sculptRadiusDp * density, sculptStrength, sculptSubtract,
            symmetryMask(), stylusPressure, stylusTiltX, stylusTiltY
        )
        sculptStroke = ok
        pendingSculptDirty = false
        if (ok) applySculptFrame() else rebuildView()
        return ok
    }

    fun sculptDrag(x: Float, y: Float): Boolean {
        if (!sculptMode || !sculptStroke) return false
        pendingSculptX = x
        pendingSculptY = y
        pendingSculptDirty = true
        if (!sculptFrameScheduled) {
            sculptFrameScheduled = true
            Choreographer.getInstance().postFrameCallback {
                sculptFrameScheduled = false
                if (pendingSculptDirty && sculptStroke) processSculptDrag()
            }
        }
        return true
    }

    private fun processSculptDrag() {
        if (!sculptMode || !sculptStroke) return
        pendingSculptDirty = false
        val ok = NativeBridge.sculptStroke(
            handle, pendingSculptX, pendingSculptY, sculptBrush, sculptRadiusDp * density,
            sculptStrength, sculptSubtract, symmetryMask(), stylusPressure, stylusTiltX, stylusTiltY
        )
        if (!ok) return
        applySculptFrame()
    }

    fun endSculpt(commit: Boolean) {
        if (!sculptStroke) {
            if (sculptMode) {
                rebuildGeometry()
                rebuildView()
            }
            return
        }
        if (pendingSculptDirty) processSculptDrag()
        sculptStroke = false
        pendingSculptDirty = false
        NativeBridge.sculptEnd(handle, commit)
        if (commit) {
            val parsed = refreshSceneOnly()
            if (parsed.sculptFast) {
                // The sparse sculpt path already updated the surface; only overlays need a refresh.
                rebuildOverlays()
                rebuildView()
            } else {
                rebuildGeometry()
                rebuildView()
            }
        } else {
            refresh()
        }
    }

    fun remeshSculpt() {
        val active = scene.objects.getOrNull(scene.active)
        val faces = active?.faces ?: 0
        val verts = active?.verts ?: 0
        sculptConfirmText = "A malha atual tem $faces faces e $verts vértices. A remalhagem por voxels " +
            "na resolução $sculptRemeshResolution reconstrói a superfície inteira e pode gerar muito mais " +
            "faces, consumindo memória proporcional. Continuar?"
        pendingSculptConfirm = 1
    }

    fun subdivideSculpt() {
        val active = scene.objects.getOrNull(scene.active)
        val faces = active?.faces ?: 0
        val verts = active?.verts ?: 0
        val nextFaces = faces * 4
        val nextVerts = verts * 2
        sculptConfirmText = "A malha atual tem $faces faces e $verts vértices. Subdividir com Catmull-Clark " +
            "deve levar a cerca de $nextFaces faces e $nextVerts vértices. Continuar?"
        pendingSculptConfirm = 2
    }

    fun confirmSculptOp() {
        val op = pendingSculptConfirm
        pendingSculptConfirm = 0
        when (op) {
            1 -> {
                val maxDim = scene.dims.maxOrNull()?.takeIf { it > 1.0e-4f } ?: 1f
                val voxel = (maxDim / sculptRemeshResolution.toFloat()).coerceAtLeast(1.0e-4f)
                report(
                    NativeBridge.sculptRemesh(handle, voxel),
                    "Malha remalhada por voxels: resolução $sculptRemeshResolution",
                    NativeBridge.getLastError(handle).ifBlank { "Não foi possível remalhar a malha" }
                )
            }
            2 -> report(
                NativeBridge.sculptSubdivide(handle),
                "Malha subdividida para escultura",
                NativeBridge.getLastError(handle).ifBlank { "Não foi possível subdividir a malha" }
            )
        }
    }

    fun dismissSculptConfirm() {
        pendingSculptConfirm = 0
    }

    // ---- Painting ----------------------------------------------------------

    fun changePaintMode(on: Boolean) {
        if (paintMode == on) return
        if (!on) endPaint(true)
        if (on && sculptMode) {
            if (sculptStroke) endSculpt(true)
            NativeBridge.setSculptMode(handle, false)
            sculptMode = false
        }
        NativeBridge.setPaintMode(handle, on)
        paintMode = on
        paintStroke = false
        if (on) {
            tool = TOOL_SELECT
            marqueeArmed = false
            loopArmed = false
            bisectArmed = false
            cursorPickArmed = false
            if (knifeArmed) NativeBridge.knifeCancel(handle)
            knifeArmed = false
        }
        refresh()
        showMessage(if (on) "Pintura: arraste na malha e use o painel Pintura" else "Modo Pintura desligado")
    }

    fun togglePaintMode() {
        changePaintMode(!paintMode)
    }

    fun choosePaintTool(value: Int) {
        paintTool = value.coerceIn(0, PAINT_TOOL_NAMES.size - 1)
        if (paintTool == PAINT_FILTER || paintTool == PAINT_EYEDROPPER) {
            paintMask = false
        }
    }

    fun choosePaintDomain(domain: Int) {
        paintDomain = domain.coerceIn(0, 2)
        if (paintMode) NativeBridge.setPaintDomain(handle, paintDomain)
        refreshSceneOnly(updateUv = false)
        publish()
    }

    fun changePaintRadiusDp(value: Float) {
        paintRadiusDp = value.coerceIn(4f, 180f)
    }

    fun changePaintStrength(value: Float) {
        paintStrength = value.coerceIn(0.02f, 1f)
    }

    fun changePaintHardness(value: Float) {
        paintHardness = value.coerceIn(0f, 0.98f)
    }

    fun changePaintMask(value: Boolean) {
        paintMask = value && paintTool != PAINT_EYEDROPPER && paintTool != PAINT_FILTER
    }

    fun setPaintColor(colorHex: String) {
        paintColorHex = colorHex
    }

    fun choosePaintSourceImage(index: Int) {
        paintSourceImage = index
    }

    fun changePaintProjectScale(value: Float) {
        paintProjectScale = value.coerceIn(0.1f, 16f)
    }

    fun paintAddLayer() {
        val index = NativeBridge.paintAddLayer(handle, "", 512)
        if (index >= 0) {
            refresh()
            showMessage("Camada de pintura adicionada")
        } else {
            showMessage("Selecione um objeto com material para pintar")
        }
    }

    fun paintRemoveLayer(index: Int) {
        if (NativeBridge.paintRemoveLayer(handle, index)) refresh()
    }

    fun paintSelectLayer(index: Int) {
        if (NativeBridge.paintSelectLayer(handle, index)) {
            refreshSceneOnly()
        }
    }

    fun paintUpdateLayer(
        index: Int, opacity: Float, blend: Int, visible: Boolean, maskInvert: Boolean, maskStrength: Float
    ) {
        if (NativeBridge.paintUpdateLayer(
                handle, index, opacity.coerceIn(0f, 1f), blend.coerceIn(0, 7),
                visible, maskInvert, maskStrength.coerceIn(0f, 1f)
            )
        ) {
            refresh()
        }
    }

    fun paintRenameLayer(index: Int, name: String) {
        if (NativeBridge.paintRenameLayer(handle, index, name.trim())) {
            refresh()
            showMessage("Camada renomeada")
        } else {
            showMessage("Nome inválido")
        }
    }

    fun paintMoveLayer(index: Int, delta: Int) {
        if (NativeBridge.paintMoveLayer(handle, index, delta)) refresh()
    }

    fun paintToggleLayerMask(index: Int, enabled: Boolean) {
        if (NativeBridge.paintSetLayerMask(handle, index, enabled)) refresh()
    }

    fun paintFillVertex(selectedOnly: Boolean) {
        val rgb = hexToRgb(paintColorHex)
        if (NativeBridge.paintVertexFill(handle, rgb[0], rgb[1], rgb[2], 1f, selectedOnly)) {
            refresh()
            showMessage(if (selectedOnly) "Faces selecionadas preenchidas" else "Vértices preenchidos")
        } else {
            showMessage(if (selectedOnly) "Selecione faces ou vértices" else "Nada para preencher")
        }
    }

    fun paintFilterLayer() {
        val rgb = hexToRgb(paintColorHex)
        if (NativeBridge.paintFilter(handle, rgb[0], rgb[1], rgb[2], 1f, paintStrength, paintMask)) {
            refresh()
            showMessage(if (paintMask) "Máscara filtrada" else "Filtro aplicado à camada ativa")
        } else {
            showMessage("Crie uma camada de pintura antes de filtrar")
        }
    }

    fun bakePaintTexture(kind: Int, size: Int) {
        val index = NativeBridge.bakeTexture(handle, kind, size.coerceIn(64, 2048), "", 24)
        if (index >= 0) {
            refresh()
            val name = scene.images.getOrNull(index)?.name ?: "Textura"
            showMessage("Textura assada: $name")
        } else {
            val error = try { NativeBridge.getLastError(handle) } catch (e: Throwable) { "" }
            showMessage(error.ifEmpty { "Não foi possível assar a textura" })
        }
    }

    private fun rawSourceImage(): Int {
        val preferred = scene.images.getOrNull(paintSourceImage)
        if (preferred != null && preferred.mime == "image/x-caligo-rgba") return paintSourceImage
        return scene.images.firstOrNull { it.mime == "image/x-caligo-rgba" }?.index ?: -1
    }

    private fun refreshImageState() {
        imageVersion = try {
            NativeBridge.getImageSignature(handle)
        } catch (e: Throwable) {
            0L
        }
        imageCount = try {
            NativeBridge.getImageCount(handle)
        } catch (e: Throwable) {
            0
        }
    }

    private fun previewPaintFrame() {
        if (!paintMode || !paintStroke) return
        if (paintDomain == 0) {
            NativeBridge.paintPreview(handle)
            refreshImageState()
            publish()
        } else {
            rebuildGeometry()
            publish()
        }
    }

    fun beginPaint(x: Float, y: Float): Boolean {
        if (!paintMode || scene.active < 0) return false
        val rgb = hexToRgb(paintColorHex)
        val radiusPx = paintRadiusDp * density
        if (paintTool == PAINT_EYEDROPPER) {
            val out = FloatArray(4)
            if (NativeBridge.paintPickColor(handle, x, y, out)) {
                paintColorHex = rgbToHex(out[0], out[1], out[2])
                addRecentColor(paintColorHex)
                showMessage("Cor capturada")
            }
            return false
        }
        if (paintTool == PAINT_FILTER) {
            paintFilterLayer()
            return false
        }
        val ok = if (paintTool == PAINT_PROJECT) {
            val source = rawSourceImage()
            if (source < 0) {
                showMessage("Adicione uma textura procedural ou camada para projetar")
                return false
            }
            NativeBridge.paintBeginProject(
                handle, x, y, source, radiusPx, paintStrength, paintProjectScale, 0f, 0f, 0f, paintMask
            )
        } else {
            NativeBridge.paintBegin(
                handle, x, y, rgb[0], rgb[1], rgb[2], 1f, radiusPx, paintStrength, paintHardness, paintTool, paintMask
            )
        }
        paintStroke = ok
        pendingPaintDirty = false
        if (ok) {
            previewPaintFrame()
        } else {
            val error = try { NativeBridge.getLastError(handle) } catch (e: Throwable) { "" }
            if (error.isNotEmpty()) showMessage(error)
        }
        return ok
    }

    fun paintDrag(x: Float, y: Float): Boolean {
        if (!paintMode || !paintStroke) return false
        pendingPaintX = x
        pendingPaintY = y
        pendingPaintDirty = true
        if (!paintFrameScheduled) {
            paintFrameScheduled = true
            Choreographer.getInstance().postFrameCallback {
                paintFrameScheduled = false
                if (pendingPaintDirty && paintStroke) processPaintDrag()
            }
        }
        return true
    }

    private fun processPaintDrag() {
        if (!paintMode || !paintStroke) return
        pendingPaintDirty = false
        if (!NativeBridge.paintStroke(handle, pendingPaintX, pendingPaintY)) return
        previewPaintFrame()
    }

    fun endPaint(commit: Boolean) {
        if (!paintStroke) {
            if (paintMode) publish()
            return
        }
        if (pendingPaintDirty) processPaintDrag()
        paintStroke = false
        pendingPaintDirty = false
        NativeBridge.paintEnd(handle, commit)
        refresh()
    }

    // ---- Phase 1: materials, collections, attributes -----------------------

    private fun setMaterialSlot(
        slot: Int,
        colorHex: String,
        roughness: Float,
        metalness: Float,
        emissive: FloatArray,
        emission: Float,
        opacity: Float,
        image: Int
    ): Boolean {
        val active = scene.objects.getOrNull(scene.active) ?: return false
        val mat = active.materials.getOrNull(slot) ?: return false
        val rgb = hexToRgb(colorHex)
        val ok = NativeBridge.setMaterialSlotFull(
            handle, slot, rgb[0], rgb[1], rgb[2], roughness, metalness,
            emissive[0], emissive[1], emissive[2], emission, opacity, image,
            mat.normalImage, mat.mrImage, mat.occlusionImage,
            mat.normalStrength, mat.occlusionStrength, mat.mapMode,
            mat.scaleU, mat.scaleV, mat.offsetU, mat.offsetV, mat.rotation
        )
        if (ok) refreshGeometryOnly()
        return ok
    }

    private fun updateMaterialSlot(slot: Int, transform: (MaterialUi) -> MaterialUi): Boolean {
        val active = scene.objects.getOrNull(scene.active) ?: return false
        val mat = active.materials.getOrNull(slot) ?: return false
        val next = transform(mat)
        val rgb = hexToRgb(next.colorHex)
        val ok = NativeBridge.setMaterialSlotFull(
            handle, slot, rgb[0], rgb[1], rgb[2], next.roughness, next.metalness,
            next.emissive[0], next.emissive[1], next.emissive[2], next.emission, next.opacity,
            next.image, next.normalImage, next.mrImage, next.occlusionImage,
            next.normalStrength, next.occlusionStrength, next.mapMode,
            next.scaleU, next.scaleV, next.offsetU, next.offsetV, next.rotation
        )
        if (ok) refreshGeometryOnly()
        return ok
    }

    private fun activeMaterialUi(): MaterialUi? {
        val active = scene.objects.getOrNull(scene.active) ?: return null
        return active.materials.getOrNull(active.matSlot)
    }

    fun addMaterialSlot() {
        NativeBridge.addMaterialSlot(handle)
        refresh()
    }

    fun removeMaterialSlot(slot: Int) {
        if (NativeBridge.removeMaterialSlot(handle, slot)) refresh()
    }

    fun setActiveMaterialSlot(slot: Int) {
        if (NativeBridge.setActiveMaterialSlot(handle, slot)) refresh()
    }

    fun assignMaterialSlot(slot: Int, selectedOnly: Boolean) {
        if (NativeBridge.assignMaterialSlot(handle, slot, selectedOnly)) {
            refresh()
            showMessage(if (selectedOnly) "Material atribuído às faces selecionadas" else "Material atribuído ao objeto")
        } else {
            showMessage("Selecione faces no modo Face para atribuir o material")
        }
    }

    fun setMaterialSlotColor(slot: Int, colorHex: String) {
        val active = scene.objects.getOrNull(scene.active) ?: return
        val mat = active.materials.getOrNull(slot) ?: return
        if (setMaterialSlot(slot, colorHex, mat.roughness, mat.metalness, mat.emissive, mat.emission, mat.opacity, mat.image)) {
            addRecentColor(colorHex)
        }
    }

    fun setMaterialSlotRoughness(slot: Int, roughness: Float) {
        val active = scene.objects.getOrNull(scene.active) ?: return
        val mat = active.materials.getOrNull(slot) ?: return
        setMaterialSlot(slot, mat.colorHex, roughness, mat.metalness, mat.emissive, mat.emission, mat.opacity, mat.image)
    }

    fun setMaterialSlotMetalness(slot: Int, metalness: Float) {
        val active = scene.objects.getOrNull(scene.active) ?: return
        val mat = active.materials.getOrNull(slot) ?: return
        setMaterialSlot(slot, mat.colorHex, mat.roughness, metalness, mat.emissive, mat.emission, mat.opacity, mat.image)
    }

    fun setMaterialEmissiveColor(slot: Int, colorHex: String) {
        val rgb = hexToRgb(colorHex)
        updateMaterialSlot(slot) { it.copy(emissive = floatArrayOf(rgb[0], rgb[1], rgb[2])) }
    }

    fun setMaterialOpacity(slot: Int, opacity: Float) {
        updateMaterialSlot(slot) { it.copy(opacity = opacity.coerceIn(0f, 1f)) }
    }

    fun setMaterialEmission(slot: Int, emission: Float) {
        updateMaterialSlot(slot) { it.copy(emission = emission.coerceIn(0f, 20f)) }
    }

    fun setMaterialNormalStrength(slot: Int, strength: Float) {
        updateMaterialSlot(slot) { it.copy(normalStrength = strength.coerceIn(0f, 4f)) }
    }

    fun setMaterialOcclusionStrength(slot: Int, strength: Float) {
        updateMaterialSlot(slot) { it.copy(occlusionStrength = strength.coerceIn(0f, 1f)) }
    }

    fun setMaterialMapMode(slot: Int, mode: Int) {
        updateMaterialSlot(slot) { it.copy(mapMode = mode.coerceIn(0, 4)) }
    }

    fun setMaterialScaleU(slot: Int, value: Float) {
        updateMaterialSlot(slot) { it.copy(scaleU = value.coerceIn(-64f, 64f)) }
    }

    fun setMaterialScaleV(slot: Int, value: Float) {
        updateMaterialSlot(slot) { it.copy(scaleV = value.coerceIn(-64f, 64f)) }
    }

    fun setMaterialOffsetU(slot: Int, value: Float) {
        updateMaterialSlot(slot) { it.copy(offsetU = value.coerceIn(-64f, 64f)) }
    }

    fun setMaterialOffsetV(slot: Int, value: Float) {
        updateMaterialSlot(slot) { it.copy(offsetV = value.coerceIn(-64f, 64f)) }
    }

    fun setMaterialRotation(slot: Int, radians: Float) {
        updateMaterialSlot(slot) { it.copy(rotation = radians.coerceIn(-64f, 64f)) }
    }

    fun setMaterialImage(slot: Int, kind: Int, image: Int) {
        updateMaterialSlot(slot) {
            when (kind) {
                0 -> it.copy(image = image)
                1 -> it.copy(normalImage = image)
                2 -> it.copy(mrImage = image)
                else -> it.copy(occlusionImage = image)
            }
        }
    }

    fun addProceduralTexture(kind: Int) {
        val active = scene.objects.getOrNull(scene.active)
        val mat = activeMaterialUi()
        val seed = (scene.images.size * 17 + kind * 31 + 3) and 0x7FFFFFFF
        val index = NativeBridge.addProceduralTexture(
            handle, kind.coerceIn(0, 6), 256, 256, seed, 1.0f,
            0.86f, 0.86f, 0.86f, 0.24f, 0.26f, 0.30f
        )
        if (index < 0) {
            showMessage("Não foi possível gerar a textura procedural")
            return
        }
        if (active != null && mat != null && !mat.useNodes) {
            if (updateMaterialSlot(active.matSlot) { it.copy(image = index) }) {
                showMessage("Textura procedural aplicada à cor base")
                return
            }
        }
        refresh()
        showMessage("Textura procedural criada")
    }

    fun addImageRgba(name: String, width: Int, height: Int, rgba: ByteArray, assignKind: Int = 0) {
        val index = NativeBridge.addImageRgba(handle, name, width, height, rgba)
        if (index < 0) {
            showMessage("Não foi possível adicionar a imagem")
            return
        }
        val active = scene.objects.getOrNull(scene.active)
        val mat = activeMaterialUi()
        if (active != null && mat != null && !mat.useNodes) {
            if (updateMaterialSlot(active.matSlot) {
                    when (assignKind) {
                        0 -> it.copy(image = index)
                        1 -> it.copy(normalImage = index)
                        2 -> it.copy(mrImage = index)
                        else -> it.copy(occlusionImage = index)
                    }
                }) {
                showMessage("Imagem adicionada ao material")
                return
            }
        }
        refresh()
        showMessage("Imagem adicionada")
    }

    fun importImageFromUri(uri: Uri) {
        try {
            val resolver = getApplication<Application>().contentResolver
            var displayName = "Imagem importada"
            try {
                resolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
                    if (cursor.moveToFirst()) {
                        val nameIndex = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                        if (nameIndex >= 0) {
                            val queried = cursor.getString(nameIndex)
                            if (!queried.isNullOrBlank()) displayName = queried
                        }
                    }
                }
            } catch (e: Throwable) {
                // Keep the fallback name if the provider does not expose a display name.
            }
            val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            resolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, bounds) }
            if (bounds.outWidth <= 0 || bounds.outHeight <= 0) {
                showMessage("Arquivo de imagem inválido")
                return
            }
            var sample = 1
            while (bounds.outWidth / sample > 2048 || bounds.outHeight / sample > 2048) sample *= 2
            val options = BitmapFactory.Options().apply { inSampleSize = sample }
            val bitmap = resolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, options) }
            if (bitmap == null) {
                showMessage("Não foi possível ler a imagem")
                return
            }
            val width = bitmap.width
            val height = bitmap.height
            val pixels = IntArray(width * height)
            bitmap.getPixels(pixels, 0, width, 0, 0, width, height)
            bitmap.recycle()
            val rgba = ByteArray(width * height * 4)
            for (i in pixels.indices) {
                val color = pixels[i]
                val offset = i * 4
                rgba[offset] = ((color shr 16) and 0xFF).toByte()
                rgba[offset + 1] = ((color shr 8) and 0xFF).toByte()
                rgba[offset + 2] = (color and 0xFF).toByte()
                rgba[offset + 3] = ((color ushr 24) and 0xFF).toByte()
            }
            addImageRgba(displayName, width, height, rgba, 0)
        } catch (e: OutOfMemoryError) {
            showMessage("Memória insuficiente para importar a imagem")
        } catch (e: Throwable) {
            showMessage("Não foi possível importar a imagem")
        }
    }

    fun chooseViewMode(mode: Int) {
        val next = mode.coerceIn(0, 3)
        if (viewMode == next) return
        viewMode = next
        publish()
    }

    fun setMaterialNodesEnabled(enabled: Boolean) {
        if (NativeBridge.materialSetNodesEnabled(handle, enabled)) {
            refresh()
            showMessage(if (enabled) "Nós do material ativados" else "Nós do material desativados")
        }
    }

    fun resetMaterialGraph() {
        if (NativeBridge.materialResetGraph(handle)) {
            refresh()
            showMessage("Grafo padrão restaurado")
        }
    }

    fun addMaterialNode(type: Int) {
        val mat = activeMaterialUi() ?: return
        val count = mat.nodes.size
        val x = 40f + (count % 4) * 190f
        val y = 40f + (count / 4) * 120f
        if (NativeBridge.materialAddNode(handle, type, x, y) > 0) refresh()
    }

    fun removeMaterialNode(nodeId: Int) {
        if (NativeBridge.materialRemoveNode(handle, nodeId)) {
            refresh()
        } else {
            showMessage("Este nó não pode ser removido")
        }
    }

    fun updateMaterialNode(nodeId: Int, params: FloatArray, colorA: FloatArray, colorB: FloatArray) {
        if (NativeBridge.materialUpdateNode(handle, nodeId, params, colorA, colorB)) refresh()
    }

    fun moveMaterialNode(nodeId: Int, x: Float, y: Float) {
        if (NativeBridge.materialMoveNode(handle, nodeId, x, y)) refresh()
    }

    fun addMaterialLink(fromNode: Int, fromSocket: Int, toNode: Int, toSocket: Int) {
        if (NativeBridge.materialAddLink(handle, fromNode, fromSocket, toNode, toSocket)) {
            refresh()
            showMessage("Nós conectados")
        } else {
            showMessage("Conexão inválida ou criaria um ciclo")
        }
    }

    fun removeMaterialLink(linkIndex: Int) {
        if (NativeBridge.materialRemoveLink(handle, linkIndex)) refresh()
    }

    fun addCollection() {
        NativeBridge.addCollection(handle, "Coleção ${scene.collections.size + 1}")
        refresh()
    }

    fun setCollectionVisible(index: Int, visible: Boolean) {
        if (NativeBridge.setCollectionVisible(handle, index, visible)) refreshGeometryOnly()
    }

    fun setActiveObjectCollection(index: Int) {
        if (NativeBridge.setObjectCollection(handle, scene.active, index)) {
            refresh()
            showMessage("Objeto movido para ${scene.collections.getOrNull(index)?.name ?: "coleção"}")
        }
    }

    fun setActiveObjectParent(parent: Int) {
        if (NativeBridge.setObjectParent(handle, scene.active, parent)) {
            refresh()
            showMessage(if (parent < 0) "Hierarquia removida" else "Pai definido")
        } else {
            showMessage("Hierarquia inválida: um objeto não pode ser pai de si mesmo ou de um descendente")
        }
    }

    fun toggleEdgeSeam() {
        if (NativeBridge.setSelectedEdgesMark(handle, 1, true)) {
            refreshOverlayOnly()
            showMessage("Costura aplicada às arestas selecionadas")
        } else {
            showMessage("Selecione arestas no modo Aresta")
        }
    }

    fun toggleEdgeSharp() {
        if (NativeBridge.setSelectedEdgesMark(handle, 2, true)) {
            refreshOverlayOnly()
            showMessage("Aresta marcada como viva")
        } else {
            showMessage("Selecione arestas no modo Aresta")
        }
    }

    fun setEdgeCrease(crease: Float) {
        if (NativeBridge.setSelectedEdgesCrease(handle, crease)) refreshOverlayOnly()
    }

    fun setEdgeBevelWeight(weight: Float) {
        if (NativeBridge.setSelectedEdgesBevelWeight(handle, weight)) refreshOverlayOnly()
    }

    fun clearEdgeMarks() {
        if (NativeBridge.clearSelectedEdgeMarks(handle)) refreshOverlayOnly()
    }

    fun addVertexGroup() {
        val active = scene.objects.getOrNull(scene.active) ?: return
        NativeBridge.addVertexGroup(handle, "Grupo ${active.groups + 1}")
        refresh()
    }

    fun removeVertexGroup(index: Int) {
        if (NativeBridge.removeVertexGroup(handle, index)) refresh()
    }

    fun assignVertexGroup(index: Int) {
        if (NativeBridge.assignVertexGroup(handle, index, 1f)) {
            refresh()
            showMessage("Seleção atribuída ao grupo")
        } else {
            showMessage("Selecione vértices para atribuir ao grupo")
        }
    }

    fun generateBoxUVs() {
        if (NativeBridge.generateBoxUVs(handle, 1f)) {
            refresh()
            showMessage("UVs em caixa geradas")
        } else {
            showMessage("Nada para mapear")
        }
    }

    // ---- UV tools (Phase 5) ----

    fun showUvEditor(visible: Boolean) {
        uvEditorVisible = visible
        refreshUvEditor()
    }

    fun chooseUvSelectMode(mode: Int) {
        uvSelectMode = mode.coerceIn(0, 1)
    }

    private fun uvResult(ok: Boolean, okMessage: String, failMessage: String) {
        if (ok) {
            refresh()
            showMessage(okMessage)
        } else {
            showMessage(failMessage)
        }
    }

    fun uvAddLayer(copy: Boolean) {
        if (NativeBridge.uvAddLayer(handle, "", copy) >= 0) {
            refresh()
            showMessage(if (copy) "Camada UV copiada" else "Camada UV vazia adicionada")
        } else {
            showMessage("Nenhum objeto ativo")
        }
    }

    fun uvRemoveLayer(index: Int) {
        uvResult(NativeBridge.uvRemoveLayer(handle, index), "Camada UV removida", "Mantenha ao menos uma camada UV")
    }

    fun uvSetActiveLayer(index: Int) {
        if (NativeBridge.uvSetActiveLayer(handle, index)) refresh()
    }

    fun uvRenameLayer(index: Int, name: String) {
        uvResult(NativeBridge.uvRenameLayer(handle, index, name.trim()), "Camada UV renomeada", "Nome inválido")
    }

    fun uvUnwrap(mode: Int) {
        val label = when (mode) {
            0 -> "Desdobrado por ângulo"
            1 -> "Desdobrado conformal"
            else -> "Desdobrado com mínimo esticamento"
        }
        uvResult(NativeBridge.uvUnwrap(handle, mode), label, "Escolha costuras ou use projeção")
    }

    fun uvProject(mode: Int, scale: Float, axis: Int) {
        uvResult(NativeBridge.uvProject(handle, mode, scale, axis), "Projeção UV aplicada", "Nada para mapear")
    }

    fun uvProjectFromView() {
        uvResult(NativeBridge.uvProjectFromView(handle), "UVs projetadas da vista", "Nada para mapear")
    }

    fun uvMarkSharpSeams(angle: Float) {
        val marked = NativeBridge.uvMarkSharpSeams(handle, angle)
        if (marked > 0) {
            refresh()
            showMessage("$marked arestas marcadas como costura")
        } else {
            showMessage("Nenhuma aresta nova acima do ângulo")
        }
    }

    fun uvClearSeams() {
        uvResult(NativeBridge.uvClearSeams(handle), "Costuras removidas", "Não havia costuras")
    }

    fun uvPack(margin: Float, rotate: Boolean) {
        uvResult(NativeBridge.uvPack(handle, margin, rotate), "Ilhas empacotadas em 0 a 1", "Nada para empacotar")
    }

    fun uvStitch() {
        uvResult(NativeBridge.uvStitch(handle), "Ilhas costuradas", "Selecione arestas de costura no modo Aresta")
    }

    fun uvWeld() {
        uvResult(NativeBridge.uvWeld(handle), "Costura soldada", "Selecione arestas de costura no modo Aresta")
    }

    fun uvSetTexelDensity(pixels: Float, size: Float) {
        uvResult(NativeBridge.uvSetTexelDensity(handle, pixels, size), "Densidade de texel aplicada", "Nada para ajustar")
    }

    fun uvCopyTexelDensity(all: Boolean) {
        uvResult(NativeBridge.uvCopyTexelDensity(handle, all), "Densidade copiada", "Sem ilhas para copiar")
    }

    fun uvTransform(kind: Int, value: Float, axis: Int) {
        uvResult(NativeBridge.uvTransform(handle, kind, value, axis), "UVs transformadas", "Nada para transformar")
    }

    fun uvAlign(axis: Int, mode: Int) {
        uvResult(NativeBridge.uvAlign(handle, axis, mode), "Ilhas alinhadas", "Nada para alinhar")
    }

    fun uvDistribute(axis: Int) {
        uvResult(NativeBridge.uvDistribute(handle, axis), "Ilhas distribuídas", "Precisa de ao menos três ilhas")
    }

    fun uvMirror(axis: Int) {
        uvResult(NativeBridge.uvMirror(handle, axis), "UVs espelhadas", "Nada para espelhar")
    }

    fun uvEditorPick(u: Float, v: Float, island: Boolean, op: Int, tolerance: Float) {
        if (NativeBridge.uvEditorPick(handle, u, v, if (island) 3 else 2, op, tolerance)) {
            refresh()
        } else if (op == 0) {
            refresh()
        }
    }

    fun uvEditorBoxSelect(u0: Float, v0: Float, u1: Float, v1: Float, island: Boolean, op: Int) {
        if (NativeBridge.uvEditorBoxSelect(handle, u0, v0, u1, v1, if (island) 3 else 2, op)) {
            refresh()
        }
    }

    fun uvEditorPickVertex(u: Float, v: Float, op: Int, tolerance: Float) {
        if (NativeBridge.uvEditorPickVertex(handle, u, v, op, tolerance)) {
            refresh()
        }
    }

    fun uvEditorBoxSelectVertex(u0: Float, v0: Float, u1: Float, v1: Float, op: Int) {
        if (NativeBridge.uvEditorBoxSelectVertex(handle, u0, v0, u1, v1, op)) {
            refresh()
        }
    }

    fun uvEditorPickEdge(u: Float, v: Float, op: Int, tolerance: Float) {
        if (NativeBridge.uvEditorPickEdge(handle, u, v, op, tolerance)) {
            refresh()
        }
    }

    fun uvEditorBoxSelectEdge(u0: Float, v0: Float, u1: Float, v1: Float, op: Int) {
        if (NativeBridge.uvEditorBoxSelectEdge(handle, u0, v0, u1, v1, op)) {
            refresh()
        }
    }

    fun uvEditorPickIsland(u: Float, v: Float, op: Int) {
        if (NativeBridge.uvEditorPickIsland(handle, u, v, op)) {
            refresh()
        }
    }

    fun uvIslandStats(): String? {
        return NativeBridge.uvIslandStats(handle)
    }

    fun convertCurveToMesh(thickness: Float = 0.02f) {
        if (NativeBridge.curveToMesh(handle, thickness)) {
            refresh()
            showMessage("Curva convertida em malha")
        } else {
            showMessage("Selecione uma curva primeiro")
        }
    }

    fun exportUVLayout(png: Boolean, size: Int, transparent: Boolean) {
        if (importRunning || exportRunning) {
            showMessage("Aguarde a operação atual terminar")
            return
        }
        val ext = if (png) "png" else "svg"
        val app = getApplication<Application>()
        val tmp = File(app.cacheDir, "caligo_uv_${System.currentTimeMillis()}.$ext")
        val baseName = sanitizeName(scene.name).ifEmpty { "modelo" }
        val display = "${baseName}_uv.$ext"
        val docHandle = handle
        exportRunning = true
        exportState = "Exportando $display"
        autosaveHandler.removeCallbacks(autosaveTask)
        val mainHandler = Handler(Looper.getMainLooper())
        Thread {
            var message = "Nada para exportar"
            var succeeded = false
            try {
                val ok = NativeBridge.exportUVLayout(docHandle, tmp.absolutePath, png, size, 1.5f, transparent)
                if (ok && tmp.exists() && tmp.length() > 0L) {
                    succeeded = true
                    message = publishDownload(tmp, display, if (png) "image/png" else "image/svg+xml")
                }
            } catch (e: OutOfMemoryError) {
                message = "Memória insuficiente para exportar este layout"
            } catch (e: Exception) {
                message = "Falha ao exportar: ${e.message ?: "erro desconhecido"}"
            } finally {
                tmp.delete()
            }
            val finalMessage = message
            mainHandler.post {
                exportRunning = false
                exportState = null
                if (succeeded) {
                    val nowDirty = dirty
                    if (nowDirty && !heavyScene && handle == docHandle) {
                        autosaveHandler.postDelayed(autosaveTask, 1500)
                    }
                }
                showMessage(finalMessage)
            }
        }.start()
    }

    fun selectAll() {
        NativeBridge.selectAll(handle)
        refreshSceneOnly(updateUv = false)
        rebuildOverlays()
        publish()
    }

    fun clearSelection() {
        NativeBridge.clearSelection(handle)
        refreshSceneOnly(updateUv = false)
        rebuildOverlays()
        publish()
    }

    fun invertSelection() {
        NativeBridge.invertSelection(handle)
        refreshSceneOnly(updateUv = false)
        rebuildOverlays()
        publish()
    }

    fun cycleSelectionOp() {
        selectionOp = (selectionOp + 1) % 3
        if (selectionOp != 0 && tool != TOOL_SELECT) {
            tool = TOOL_SELECT
            marqueeArmed = false
            loopArmed = false
            publish()
        }
    }

    fun selectLinked() {
        NativeBridge.selectLinked(handle)
        refreshSceneOnly(updateUv = false)
        rebuildOverlays()
        publish()
    }

    fun selectMore() {
        NativeBridge.selectMore(handle)
        refresh()
    }

    fun selectLess() {
        NativeBridge.selectLess(handle)
        refresh()
    }

    fun selectEdgeLoop() {
        if (NativeBridge.selectEdgeLoop(handle)) {
            refreshSceneOnly(updateUv = false)
            rebuildOverlays()
            publish()
        }
        else showMessage("Selecione uma aresta no modo Aresta")
    }

    fun selectEdgeRing() {
        if (NativeBridge.selectEdgeRing(handle)) {
            refreshSceneOnly(updateUv = false)
            rebuildOverlays()
            publish()
        }
        else showMessage("Selecione uma aresta no modo Aresta")
    }

    // ---- Picking -----------------------------------------------------------

    private fun thresholdPx(): Float = when (scene.mode) {
        MODE_VERTEX -> 26f * density
        MODE_EDGE -> 20f * density
        else -> 24f * density
    }

    fun tap(x: Float, y: Float) {
        if (loopArmed) {
            val ok = NativeBridge.loopCutAt(handle, x, y, 22f * density, loopT)
            if (ok) {
                loopArmed = false
                refresh()
                showMessage("Loop cut aplicado")
            } else {
                showMessage("Toque mais perto de uma aresta")
            }
            return
        }
        NativeBridge.pick(handle, x, y, selectionOp, thresholdPx())
        refreshSceneOnly(updateUv = false)
        rebuildOverlays()
        publish()
    }

    fun boxSelect(x0: Float, y0: Float, x1: Float, y1: Float) {
        NativeBridge.boxSelect(handle, x0, y0, x1, y1, selectionOp)
        refreshSceneOnly(updateUv = false)
        rebuildOverlays()
        publish()
    }

    // ---- Projection and gizmo hit test ------------------------------------

    private fun projectToScreen(world: FloatArray): FloatArray? {
        if (viewportW <= 0 || viewportH <= 0) return null
        val vp = multiply(projM, viewM)
        val cx = vp[0] * world[0] + vp[4] * world[1] + vp[8] * world[2] + vp[12]
        val cy = vp[1] * world[0] + vp[5] * world[1] + vp[9] * world[2] + vp[13]
        val cw = vp[3] * world[0] + vp[7] * world[1] + vp[11] * world[2] + vp[15]
        if (cw <= 1.0e-5f) return null
        val nx = cx / cw
        val ny = cy / cw
        return floatArrayOf(
            (nx * 0.5f + 0.5f) * viewportW,
            (1f - (ny * 0.5f + 0.5f)) * viewportH
        )
    }

    private fun multiply(a: FloatArray, b: FloatArray): FloatArray {
        val r = FloatArray(16)
        for (c in 0..3) {
            for (row in 0..3) {
                var sum = 0f
                for (k in 0..3) sum += a[k * 4 + row] * b[c * 4 + k]
                r[c * 4 + row] = sum
            }
        }
        return r
    }

    fun canTransform(): Boolean {
        return scene.active >= 0 && (scene.mode == MODE_OBJECT || scene.selected > 0)
    }

    /**
     * Returns 0 for the center handle, 1..3 for X/Y/Z or -1 when the touch is not on the gizmo.
     */
    fun hitGizmo(px: Float, py: Float): Int {
        if (tool == TOOL_SELECT || !canTransform()) return -1
        val packet = framePacket
        if (packet.pivot[3] < 0.5f) return -1
        val pivot = floatArrayOf(packet.pivot[0], packet.pivot[1], packet.pivot[2])
        val center = projectToScreen(pivot) ?: return -1
        val length = GizmoSpec.length(packet.cameraDistance)
        val hitRadius = GizmoSpec.HIT_RADIUS_DP * density
        val centerHit = GizmoSpec.CENTER_HIT_DP * density
        val right = floatArrayOf(viewM[0], viewM[4], viewM[8])
        val up = floatArrayOf(viewM[1], viewM[5], viewM[9])
        val centerWorld = length * GizmoSpec.CENTER_RADIUS
        val centerEdge = projectToScreen(
            floatArrayOf(
                pivot[0] + right[0] * centerWorld,
                pivot[1] + right[1] * centerWorld,
                pivot[2] + right[2] * centerWorld
            )
        )
        val centerPxRadius = if (centerEdge != null) {
            hypot(centerEdge[0] - center[0], centerEdge[1] - center[1])
        } else {
            0f
        }
        val centerZone = max(centerHit, centerPxRadius + 8f * density)

        if (tool == TOOL_ROTATE) {
            var best = -1
            var bestScore = 1f
            for (ax in 1..3) {
                val dir = axisDir(ax)
                val helper = if (abs(dir[1]) < 0.9f) floatArrayOf(0f, 1f, 0f) else floatArrayOf(1f, 0f, 0f)
                val u = normalize3(cross3(dir, helper))
                val w = cross3(dir, u)
                val d = distanceToRing(pivot, u, w, length * GizmoSpec.ROTATE_RING, px, py, 44)
                if (d < hitRadius) {
                    val score = d / hitRadius
                    if (score < bestScore) {
                        bestScore = score
                        best = ax
                    }
                }
            }
            val dOuter = distanceToRing(pivot, right, up, length * GizmoSpec.ROTATE_OUTER, px, py, 60)
            if (dOuter < hitRadius) {
                val score = dOuter / hitRadius * 0.92f
                if (score < bestScore) {
                    bestScore = score
                    best = 0
                }
            }
            if (best >= 0) return best
            if (hypot(px - center[0], py - center[1]) < centerZone) return 0
            return -1
        }

        if (hypot(px - center[0], py - center[1]) < centerZone) return 0
        var best = -1
        var bestDist = hitRadius
        val startF = if (tool == TOOL_MOVE) 0.20f else 0.18f
        val endF = if (tool == TOOL_MOVE) 1.0f else GizmoSpec.SCALE_CUBE_CENTER + 0.04f
        for (ax in 1..3) {
            val dir = axisDir(ax)
            val a = projectToScreen(
                floatArrayOf(
                    pivot[0] + dir[0] * length * startF,
                    pivot[1] + dir[1] * length * startF,
                    pivot[2] + dir[2] * length * startF
                )
            ) ?: continue
            val b = projectToScreen(
                floatArrayOf(
                    pivot[0] + dir[0] * length * endF,
                    pivot[1] + dir[1] * length * endF,
                    pivot[2] + dir[2] * length * endF
                )
            ) ?: continue
            val d = distancePointSegment(px, py, a[0], a[1], b[0], b[1])
            if (d < bestDist) {
                bestDist = d
                best = ax
            }
        }
        if (best >= 0) return best
        return -1
    }

    private fun distanceToRing(
        center: FloatArray,
        u: FloatArray,
        w: FloatArray,
        radius: Float,
        px: Float,
        py: Float,
        segments: Int
    ): Float {
        var best = Float.MAX_VALUE
        var prevX = 0f
        var prevY = 0f
        var hasPrev = false
        for (s in 0..segments) {
            val ang = (s.toFloat() / segments.toFloat()) * 2f * Math.PI.toFloat()
            val ca = cos(ang) * radius
            val sa = sin(ang) * radius
            val pt = projectToScreen(
                floatArrayOf(
                    center[0] + u[0] * ca + w[0] * sa,
                    center[1] + u[1] * ca + w[1] * sa,
                    center[2] + u[2] * ca + w[2] * sa
                )
            )
            if (pt != null) {
                if (hasPrev) {
                    val d = distancePointSegment(px, py, prevX, prevY, pt[0], pt[1])
                    if (d < best) best = d
                }
                prevX = pt[0]
                prevY = pt[1]
                hasPrev = true
            } else {
                hasPrev = false
            }
        }
        return best
    }

    private fun cross3(a: FloatArray, b: FloatArray): FloatArray = floatArrayOf(
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0]
    )

    private fun normalize3(a: FloatArray): FloatArray {
        val len = kotlin.math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])
        if (len < 1.0e-6f) return floatArrayOf(0f, 0f, 0f)
        return floatArrayOf(a[0] / len, a[1] / len, a[2] / len)
    }

    private fun axisDir(ax: Int): FloatArray = when (ax) {
        1 -> floatArrayOf(1f, 0f, 0f)
        2 -> floatArrayOf(0f, 1f, 0f)
        else -> floatArrayOf(0f, 0f, 1f)
    }

    private fun distancePointSegment(
        px: Float, py: Float,
        ax: Float, ay: Float,
        bx: Float, by: Float
    ): Float {
        val vx = bx - ax
        val vy = by - ay
        val len2 = vx * vx + vy * vy
        var t = 0f
        if (len2 > 1.0e-6f) {
            t = (((px - ax) * vx + (py - ay) * vy) / len2).coerceIn(0f, 1f)
        }
        val cx = ax + vx * t
        val cy = ay + vy * t
        return hypot(px - cx, py - cy)
    }

    // ---- Phase 3: precision, snapping and history --------------------------

    private fun ensureSnapTargets() {
        if (scene.snapTargets == 0) {
            NativeBridge.setSnapConfig(handle, 1 or 2 or 4 or 8 or 16, scene.snapIncrement, scene.snapRotation)
            refreshSceneOnly()
        }
    }

    fun toggleKnife() {
        if (sculptMode || paintMode) return
        if (!knifeArmed) {
            tool = TOOL_SELECT
            disarmPrecisionModes(5)
            knifeArmed = true
            showMessage("Faca: toque na malha para marcar pontos e use Concluir")
        } else {
            NativeBridge.knifeCancel(handle)
            knifeArmed = false
            refreshSceneOnly()
        }
        publish()
    }

    fun knifeTap(x: Float, y: Float) {
        if (!knifeArmed || sculptMode || paintMode) return
        if (scene.knifeActive) NativeBridge.knifeAddPoint(handle, x, y)
        else NativeBridge.knifeBegin(handle, x, y)
        refreshSceneOnly()
    }

    fun finishKnife() {
        val ok = NativeBridge.knifeFinish(handle)
        if (ok) {
            knifeArmed = false
            refresh()
            showMessage("Corte de faca aplicado")
        } else {
            refreshSceneOnly()
            showMessage("Marque ao menos dois pontos sobre a malha")
        }
    }

    fun cancelKnife() {
        NativeBridge.knifeCancel(handle)
        knifeArmed = false
        refreshSceneOnly()
        publish()
        showMessage("Faca cancelada")
    }

    fun knifeProject(cutterIndex: Int): Boolean {
        return report(
            NativeBridge.knifeProjectObject(handle, cutterIndex),
            "Knife Project aplicado",
            "Escolha um objeto cortador visível diferente do ativo"
        )
    }

    fun toggleCursorPick() {
        if (sculptMode || paintMode) return
        if (!cursorPickArmed) {
            tool = TOOL_SELECT
            disarmPrecisionModes(4)
            ensureSnapTargets()
            cursorPickArmed = true
            showMessage("Cursor 3D: toque em um alvo magnético no viewport")
        } else {
            cursorPickArmed = false
        }
        refreshSceneOnly()
        publish()
    }

    fun placeCursorAt(x: Float, y: Float) {
        ensureSnapTargets()
        val hit = NativeBridge.snapWorldAt(handle, x, y)
        if (hit.size >= 4 && hit[3] > 0.5f) {
            NativeBridge.setCursor3D(handle, hit[0], hit[1], hit[2])
            cursorPickArmed = false
            refreshSceneOnly()
            publish()
            showMessage(
                "Cursor 3D em ${formatDecimal(hit[0], 2)}, ${formatDecimal(hit[1], 2)}, ${formatDecimal(hit[2], 2)}"
            )
        } else {
            showMessage("Nenhum alvo magnético sob o toque")
        }
    }

    fun setCursor3D(x: Float, y: Float, z: Float) {
        NativeBridge.setCursor3D(handle, x, y, z)
        refreshSceneOnly()
        publish()
        showMessage("Cursor 3D atualizado")
    }

    fun setPivotMode(mode: Int) {
        val safe = mode.coerceIn(0, 5)
        NativeBridge.setPivotMode(handle, safe)
        refreshSceneOnly()
        publish()
        showMessage("Pivô: ${PIVOT_MODE_NAMES[safe] ?: "Mediana"}")
        if (safe == 1 && scene.snapTargets == 0) ensureSnapTargets()
    }

    fun setSnapTargets(mask: Int) {
        NativeBridge.setSnapConfig(handle, mask and 63, scene.snapIncrement, scene.snapRotation)
        refreshSceneOnly()
    }

    fun toggleSnapTarget(bit: Int) {
        setSnapTargets(scene.snapTargets xor bit)
    }

    fun setSnapIncrement(value: Float) {
        NativeBridge.setSnapConfig(handle, scene.snapTargets, value.coerceIn(0.001f, 100f), scene.snapRotation)
        refreshSceneOnly()
    }

    fun setSnapRotation(value: Float) {
        NativeBridge.setSnapConfig(handle, scene.snapTargets, scene.snapIncrement, value.coerceIn(0.1f, 180f))
        refreshSceneOnly()
    }

    fun setAxisLock(axis: Int) {
        val safe = axis.coerceIn(0, 3)
        NativeBridge.setAxisLock(handle, safe)
        refreshSceneOnly()
        publish()
        showMessage("Trava de eixo: ${AXIS_NAMES[safe]}")
    }

    fun setMirrorAxis(axis: Int) {
        val safe = axis.coerceIn(0, 3)
        NativeBridge.setMirrorAxis(handle, safe)
        refreshSceneOnly()
        showMessage(if (safe == 0) "Espelho de transformação desligado" else "Espelho de transformação em ${AXIS_NAMES[safe]}")
    }

    fun adjustLastOperation(paramIndex: Int, value: Float): Boolean {
        val ok = NativeBridge.adjustLastOperation(handle, paramIndex, value)
        if (ok) refresh()
        return ok
    }

    // ---- Phase 3: mesh operations ------------------------------------------

    fun extrudeAlong(dx: Float, dy: Float, dz: Float, normalScale: Float, individual: Boolean): Boolean {
        return report(
            NativeBridge.extrudeAlong(handle, dx, dy, dz, normalScale, individual),
            if (individual) "Extrusão individual ao longo do vetor" else "Extrusão ao longo do vetor",
            "Selecione faces para extrudar ao longo"
        )
    }

    fun insetDepth(amount: Float, depth: Float, region: Boolean): Boolean {
        return report(
            NativeBridge.insetDepth(handle, amount, depth, region),
            if (region) "Região inserida com profundidade" else "Face inserida com profundidade",
            "Selecione faces para inserir com profundidade"
        )
    }

    fun bevelEx(width: Float, segments: Int, profile: Float, percent: Float, angleLimitDeg: Float): Boolean {
        return report(
            NativeBridge.bevelEx(handle, width, segments.coerceIn(1, 12), profile, percent, angleLimitDeg),
            "Bisel aplicado com perfil ${formatDecimal(profile, 2)}",
            "Selecione a malha ou arestas para aplicar o bisel"
        )
    }

    fun spinEx(
        ax: Float, ay: Float, az: Float, angleDeg: Float, steps: Int,
        duplicate: Boolean, mergeEnds: Boolean
    ): Boolean {
        return report(
            NativeBridge.spinEx(handle, ax, ay, az, angleDeg, steps.coerceIn(1, 96), duplicate, mergeEnds),
            "Perfil girado em torno do eixo personalizado",
            "Selecione faces e informe um eixo de rotação válido"
        )
    }

    fun bisectPlane(
        px: Float, py: Float, pz: Float, nx: Float, ny: Float, nz: Float,
        fill: Boolean, keepSide: Int
    ): Boolean {
        return report(
            NativeBridge.bisectPlane(handle, px, py, pz, nx, ny, nz, fill, keepSide),
            "Malha cortada pelo plano",
            "O plano não cruza a malha ativa"
        )
    }

    fun slideSelection(factor: Float): Boolean {
        return report(
            NativeBridge.slideSelection(handle, factor),
            "Deslize aplicado (${formatSigned(factor, 2)})",
            "Selecione arestas ou vértices para deslizar"
        )
    }

    fun loopCutSelectedEx(cuts: Int, slide: Float, selectRing: Boolean): Boolean {
        return report(
            NativeBridge.loopCutSelectedEx(handle, cuts.coerceIn(1, 32), slide, selectRing),
            "Loop cut aplicado com ${cuts.coerceIn(1, 32)} corte(s)",
            "Selecione uma aresta na borda do corte"
        )
    }

    fun gridFill(): Boolean {
        return report(
            NativeBridge.gridFill(handle),
            "Grid Fill aplicado",
            "Selecione um contorno fechado em loop no modo Aresta"
        )
    }

    fun bridgeLoops(segments: Int, twist: Boolean): Boolean {
        return report(
            NativeBridge.bridgeLoops(handle, segments.coerceIn(1, 16), twist),
            "Ponte criada entre os loops",
            "Selecione dois loops de arestas abertos"
        )
    }

    fun bridgeFacesEx(segments: Int, twist: Boolean): Boolean {
        return report(
            NativeBridge.bridgeFacesEx(handle, segments.coerceIn(1, 16), twist),
            "Ponte criada entre as faces com ${segments.coerceIn(1, 16)} segmento(s)",
            "Selecione exatamente duas faces com o mesmo número de vértices"
        )
    }

    fun vertexTransform(op: Int, axis: Int, factor: Float): Boolean {
        val name = VERTEX_OP_NAMES.getOrElse(op) { "Vértices" }
        return report(
            NativeBridge.vertexTransform(handle, op, axis, factor),
            "$name aplicado",
            "Selecione vértices, arestas ou faces para transformar"
        )
    }

    fun rip(dx: Float, dy: Float, dz: Float, factor: Float, fill: Boolean): Boolean {
        return report(
            NativeBridge.rip(handle, dx, dy, dz, factor, fill),
            if (fill) "Rasgo criado com preenchimento" else "Rasgo criado",
            "Selecione arestas ou vértices para rasgar"
        )
    }

    fun splitSelection(): Boolean {
        return report(
            NativeBridge.splitSelection(handle),
            "Seleção dividida",
            "Selecione faces ou arestas para dividir"
        )
    }

    fun splitByEdge(): Boolean {
        return report(
            NativeBridge.splitByEdge(handle),
            "Malha dividida pela aresta",
            "Selecione uma aresta no modo Aresta"
        )
    }

    fun weldSelection(toCenter: Boolean): Boolean {
        return report(
            NativeBridge.weldSelection(handle, toCenter),
            if (toCenter) "Vértices soldados no centro" else "Vértices soldados no primeiro selecionado",
            "Selecione ao menos dois vértices"
        )
    }

    fun removeDoublesSelection(tolerance: Float): Boolean {
        return report(
            NativeBridge.removeDoublesSelection(handle, tolerance),
            "Vértices próximos fundidos",
            "Nenhum vértice dentro da distância"
        )
    }

    fun removeDegenerate(tolerance: Float): Boolean {
        return report(
            NativeBridge.removeDegenerate(handle, tolerance),
            "Faces degeneradas removidas",
            "Nenhuma face degenerada encontrada"
        )
    }

    fun selectSimilar(criterion: Int, threshold: Float): Boolean {
        return reportSelection(
            NativeBridge.selectSimilar(handle, criterion, threshold),
            "Seleção similar aplicada",
            "Selecione um elemento de referência"
        )
    }

    fun selectBoundary(): Boolean {
        return reportSelection(
            NativeBridge.selectBoundary(handle),
            "Contorno selecionado",
            "A malha não tem bordas abertas"
        )
    }

    fun selectNonManifold(): Boolean {
        return reportSelection(
            NativeBridge.selectNonManifold(handle),
            "Arestas não manifold selecionadas",
            "Nenhuma aresta não manifold encontrada"
        )
    }

    fun selectBySides(sides: Int): Boolean {
        val safe = sides.coerceIn(3, 12)
        return reportSelection(
            NativeBridge.selectBySides(handle, safe),
            "Faces com $safe lados selecionadas",
            "Nenhuma face com esse número de lados"
        )
    }

    fun selectShortestPath(): Boolean {
        return reportSelection(
            NativeBridge.selectShortestPath(handle),
            "Caminho mais curto selecionado",
            "Selecione dois pontos de partida e chegada"
        )
    }

    // ---- Transforms --------------------------------------------------------

    fun beginTransform(kind: Int, axisValue: Int): Boolean {
        val ok = NativeBridge.beginTransform(handle, kind, axisValue)
        if (ok) {
            isTransforming = true
            activeDragAxis = axisValue
            dragKind = kind
            dragAxis = axisValue
            liveTransform = formatLiveTransform(kind, axisValue, 0f)
        }
        return ok
    }

    fun dragTransform(dx: Float, dy: Float) {
        if (!isTransforming) return
        NativeBridge.dragTransform(handle, dx, dy)
        liveTransform = formatLiveTransform(dragKind, dragAxis, NativeBridge.getTransformValue(handle))
        if (scene.mode == MODE_OBJECT && !sculptMode && !paintMode) {
            // The model matrix moves the already-uploaded surface and overlays.
            // Rebuilding wires on every touch sample made transforms stall on large meshes.
            scheduleTransformPublish()
        } else {
            scheduleTransformPublish()
        }
    }

    fun endTransform(commit: Boolean) {
        if (!isTransforming) return
        NativeBridge.endTransform(handle, commit)
        isTransforming = false
        activeDragAxis = -1
        liveTransform = null
        if (scene.mode == MODE_OBJECT && !sculptMode && !paintMode) {
            refreshSceneOnly()
            rebuildOverlays()
            rebuildView()
        } else {
            refresh()
        }
    }

    private fun formatLiveTransform(kind: Int, axisValue: Int, value: Float): String {
        val effectiveAxis = if (scene.axisLock in 1..3) scene.axisLock else axisValue
        val axisName = when (effectiveAxis) {
            1 -> "X"
            2 -> "Y"
            3 -> "Z"
            else -> "Livre"
        }
        return when (kind) {
            0 -> {
                if (effectiveAxis in 1..3) "$axisName ${formatSigned(value, 2)} u"
                else "Livre ${formatDecimal(kotlin.math.abs(value), 2)} u"
            }
            1 -> {
                val name = if (effectiveAxis in 1..3) axisName else "Câmera"
                "$name ${formatSigned(value, 1)}°"
            }
            else -> {
                if (effectiveAxis in 1..3) "$axisName ${formatDecimal(value, 2)}x"
                else "Uniforme ${formatDecimal(value, 2)}x"
            }
        }
    }

    fun toggleSnap() {
        snapEnabled = !snapEnabled
        NativeBridge.setSnap(handle, snapEnabled)
        showMessage(
            if (snapEnabled) "Snap ativo: grade 0,25 · giro 15° · escala 0,1"
            else "Snap desativado"
        )
    }

    fun toggleOverlayGrid() {
        showGrid = !showGrid
        showMessage(if (showGrid) "Grade: ligada" else "Grade: desligada")
    }

    fun toggleOverlayAxes() {
        showAxes = !showAxes
        showMessage(if (showAxes) "Eixos: ligados" else "Eixos: desligados")
    }

    fun toggleOverlayGizmo() {
        showGizmo = !showGizmo
        showMessage(if (showGizmo) "Gizmo: ligado" else "Gizmo: desligado")
    }

    fun toggleOverlayStats() {
        showStats = !showStats
        showMessage(if (showStats) "Estatísticas: ligadas" else "Estatísticas: desligadas")
    }

    fun toggleOverlayLightMarkers() {
        showLightMarkers = !showLightMarkers
        showMessage(if (showLightMarkers) "Marcadores de luz: ligados" else "Marcadores de luz: desligados")
    }

    fun toggleOverlayCameraMarker() {
        showCameraMarker = !showCameraMarker
        showMessage(if (showCameraMarker) "Marcador de câmera: ligado" else "Marcador de câmera: desligado")
    }

    fun flipNormals() {
        report(NativeBridge.flipNormals(handle), "Normais invertidas", "Nada para inverter")
    }

    fun setActiveTransform(pos: FloatArray, rotDeg: FloatArray, scale: FloatArray) {
        if (scene.active < 0) return
        NativeBridge.setActiveTransform(
            handle,
            pos[0], pos[1], pos[2],
            rotDeg[0], rotDeg[1], rotDeg[2],
            scale[0], scale[1], scale[2]
        )
        refreshTransformOnly()
    }

    fun applyTransform(kind: Int, axisValue: Int, value: Float): Boolean {
        if (abs(value) < 1.0e-6f && kind != 2) {
            return false
        }
        if (kind == 2 && value <= 1.0e-4f) {
            showMessage("A escala precisa ser maior que zero")
            return false
        }
        val ok = NativeBridge.applyTransform(handle, kind, axisValue, value)
        if (ok) {
            refresh()
        } else {
            showMessage("Nada selecionado para transformar")
        }
        return ok
    }

    // ---- Mesh operations ---------------------------------------------------

    private fun report(ok: Boolean, okMessage: String, failMessage: String): Boolean {
        if (ok) {
            refreshGeometryOnly()
            showMessage(okMessage)
        } else {
            showMessage(failMessage)
        }
        return ok
    }

    private fun reportSelection(ok: Boolean, okMessage: String, failMessage: String): Boolean {
        if (ok) {
            refreshSceneOnly(updateUv = false)
            rebuildOverlays()
            publish()
            showMessage(okMessage)
        } else {
            showMessage(failMessage)
        }
        return ok
    }

    fun extrude(distance: Float): Boolean {
        return report(
            NativeBridge.extrude(handle, distance),
            "Extrusão de ${formatValue(distance)}",
            "Selecione faces ou arestas para extrudar"
        )
    }

    fun inset(amount: Float): Boolean {
        return report(
            NativeBridge.inset(handle, amount),
            "Face inserida em ${formatValue(amount)}",
            "Selecione faces para inserir"
        )
    }

    fun bevel(width: Float): Boolean {
        return report(
            NativeBridge.bevel(handle, width),
            "Bisel de ${formatValue(width)}",
            "Selecione a malha para aplicar o bisel"
        )
    }

    fun bevelWithSegments(width: Float, segments: Int): Boolean {
        return report(
            NativeBridge.bevelSegments(handle, width, segments.coerceIn(1, 8)),
            "Bisel de ${formatValue(width)} com ${segments.coerceIn(1, 8)} segmento(s)",
            "Selecione a malha para aplicar o bisel"
        )
    }

    fun extrudeIndividual(distance: Float): Boolean {
        return report(
            NativeBridge.extrudeIndividual(handle, distance),
            "Extrusão individual de ${formatValue(distance)}",
            "Selecione faces para extrudar individualmente"
        )
    }

    fun insetRegion(amount: Float): Boolean {
        return report(
            NativeBridge.insetRegion(handle, amount),
            "Região inserida em ${formatValue(amount)}",
            "Selecione faces para inserir a região"
        )
    }

    fun spin(axis: Int, angleDeg: Float, steps: Int): Boolean {
        val axisName = AXIS_NAMES.getOrElse(axis + 1) { "Y" }
        return report(
            NativeBridge.spinSelection(handle, axis, angleDeg, steps.coerceIn(1, 96)),
            "Perfil girado ${formatValue(angleDeg)}° em $axisName",
            "Selecione faces para girar o perfil"
        )
    }

    fun recalculateNormals(): Boolean {
        return report(
            NativeBridge.recalculateNormals(handle),
            "Normais recalculadas para fora",
            "As normais já estão corretas"
        )
    }

    fun bridgeFaces(): Boolean {
        return report(
            NativeBridge.bridgeFaces(handle),
            "Ponte criada entre as faces",
            "Selecione exatamente duas faces com o mesmo número de vértices"
        )
    }

    fun subdivide(): Boolean {
        return report(
            NativeBridge.subdivide(handle),
            "Faces subdivididas",
            "Selecione faces para subdividir"
        )
    }

    fun smoothSelection(): Boolean {
        return report(
            NativeBridge.smoothSelection(handle),
            "Vértices suavizados",
            "Selecione vértices, arestas ou faces para suavizar"
        )
    }

    fun solidifyMeshOp(thickness: Float): Boolean {
        return report(
            NativeBridge.solidifyMesh(handle, thickness),
            "Malha solidificada",
            "Nada para solidificar"
        )
    }

    fun mergeByDistance(tolerance: Float): Boolean {
        return report(
            NativeBridge.mergeByDistance(handle, tolerance),
            "Vértices próximos fundidos",
            "Nenhum vértice dentro da distância"
        )
    }

    fun fillFace(): Boolean {
        return report(
            NativeBridge.fillFace(handle),
            "Face criada",
            "Selecione um contorno fechado de vértices ou arestas"
        )
    }

    fun symmetrize(): Boolean {
        return report(
            NativeBridge.symmetrizeMesh(handle),
            "Malha simetrizada em X",
            "Não foi possível simetrizar a malha"
        )
    }

    fun inflate(distance: Float): Boolean {
        return report(
            NativeBridge.inflateSelection(handle, distance),
            "Superfície inflada em ${formatValue(distance)}",
            "Selecione vértices, arestas ou faces para inflar"
        )
    }

    fun triangulateFaces(): Boolean {
        return report(
            NativeBridge.triangulateFaces(handle),
            "Faces trianguladas",
            "Selecione faces com mais de três lados"
        )
    }

    fun pokeFaces(): Boolean {
        return report(
            NativeBridge.pokeFaces(handle),
            "Faces divididas em leque",
            "Selecione faces para dividir em leque"
        )
    }

    fun fillHoles(): Boolean {
        return report(
            NativeBridge.fillHoles(handle),
            "Buracos preenchidos",
            "A malha ativa não tem buracos abertos"
        )
    }

    fun separateSelection(): Boolean {
        return report(
            NativeBridge.separateSelection(handle),
            "Seleção separada em novo objeto",
            "Selecione algumas faces, mas não todas, no modo Face"
        )
    }

    fun joinVisibleObjects(): Boolean {
        return report(
            NativeBridge.joinObjects(handle),
            "Objetos visíveis juntados",
            "Não há outros objetos visíveis para juntar"
        )
    }

    fun separateLooseParts(): Boolean {
        return report(
            NativeBridge.separateLooseParts(handle),
            "Partes soltas separadas",
            "A malha ativa não tem partes soltas"
        )
    }

    fun applyObjectTransform(): Boolean {
        return report(
            NativeBridge.applyObjectTransform(handle),
            "Transformação aplicada à malha",
            "A transformação já está limpa"
        )
    }

    fun centerOrigin(): Boolean {
        return report(
            NativeBridge.centerOrigin(handle),
            "Origem movida para o centro da geometria",
            "A origem já está no centro da geometria"
        )
    }

    fun dropToGround(): Boolean {
        return report(
            NativeBridge.dropToGround(handle),
            "Objeto apoiado na grade",
            "O objeto já está apoiado na grade"
        )
    }

    fun setObjectDimensions(x: Float, y: Float, z: Float): Boolean {
        return report(
            NativeBridge.setObjectDimensions(handle, x, y, z),
            "Dimensões definidas",
            "Informe ao menos uma dimensão maior que zero"
        )
    }

    fun toggleProportional() {
        if (scene.mode == MODE_OBJECT) {
            showMessage("Edição proporcional funciona nos modos de malha")
            return
        }
        proportionalEnabled = !proportionalEnabled
        NativeBridge.setProportional(handle, proportionalEnabled, proportionalRadius)
        showMessage(
            if (proportionalEnabled) "Edição proporcional ativa · raio ${formatDecimal(proportionalRadius, 2)}"
            else "Edição proporcional desativada"
        )
    }

    fun applyProportionalRadius(value: Float) {
        proportionalRadius = value.coerceIn(0.1f, 10f)
        NativeBridge.setProportional(handle, proportionalEnabled, proportionalRadius)
    }

    fun cycleShading() {
        val active = scene.objects.getOrNull(scene.active) ?: run {
            showMessage("Selecione um objeto primeiro")
            return
        }
        val next = (active.shading + 1) % 3
        NativeBridge.setObjectShading(handle, next)
        refreshGeometryOnly()
        showMessage("Sombreamento: " + listOf("Plano", "Automático (40°)", "Suave")[next])
    }

    fun setShading(mode: Int) {
        NativeBridge.setObjectShading(handle, mode)
        refreshGeometryOnly()
    }

    fun mergeSelection(): Boolean {
        return report(
            NativeBridge.mergeSelection(handle),
            "Seleção mesclada",
            "Selecione ao menos dois elementos conectados para mesclar"
        )
    }

    fun dissolveSelection(): Boolean {
        return report(
            NativeBridge.dissolveSelection(handle),
            "Faces dissolvidas",
            "Selecione faces vizinhas para dissolver"
        )
    }

    fun deleteSelection(): Boolean {
        val okMsg = if (scene.mode == MODE_OBJECT) "Objeto apagado" else "Seleção apagada"
        return report(NativeBridge.deleteSelection(handle), okMsg, "Nada selecionado para apagar")
    }

    fun duplicateSelection(): Boolean {
        val okMsg = if (scene.mode == MODE_OBJECT) "Objeto duplicado" else "Faces duplicadas"
        return report(NativeBridge.duplicateSelection(handle), okMsg, "Nada selecionado para duplicar")
    }

    fun loopCutSelected(): Boolean {
        return report(
            NativeBridge.loopCutSelected(handle, loopT),
            "Loop cut aplicado",
            "Selecione uma aresta na borda do corte"
        )
    }

    fun undo() {
        val label = scene.undoLabel
        if (NativeBridge.undo(handle)) {
            if (scene.mode == MODE_OBJECT) {
                // nothing special, just refresh
            }
            refresh()
            if (label.isNotEmpty()) showMessage("Desfeito: $label")
        }
    }

    fun redo() {
        val label = scene.redoLabel
        if (NativeBridge.redo(handle)) {
            refresh()
            if (label.isNotEmpty()) showMessage("Refeito: $label")
        }
    }

    fun undoSteps(count: Int) {
        var done = 0
        for (i in 0 until count) {
            if (NativeBridge.undo(handle)) done++ else break
        }
        if (done > 0) {
            refresh()
            showMessage("Desfeitas $done ação(ões)")
        }
    }

    fun redoSteps(count: Int) {
        var done = 0
        for (i in 0 until count) {
            if (NativeBridge.redo(handle)) done++ else break
        }
        if (done > 0) {
            refresh()
            showMessage("Refeitas $done ação(ões)")
        }
    }

    // ---- Lights ------------------------------------------------------------

    fun addLight(type: Int) {
        val index = NativeBridge.addLight(handle, type)
        if (index >= 0) {
            refreshStateOnly()
            rebuildOverlays()
            rebuildView()
            showMessage("${LIGHT_TYPE_NAMES.getOrElse(type) { "Luz" }} adicionada")
        }
    }

    fun selectLight(index: Int) {
        NativeBridge.selectLight(handle, index)
        refreshSceneOnly()
        rebuildOverlays()
        rebuildView()
    }

    fun deleteLight(index: Int) {
        if (NativeBridge.deleteLight(handle, index)) {
            refreshStateOnly()
            rebuildOverlays()
            rebuildView()
            showMessage("Luz removida")
        }
    }

    fun setLightType(index: Int, type: Int) {
        if (NativeBridge.setLightType(handle, index, type)) refreshStateOnly()
    }

    fun setLightAreaSize(index: Int, sizeX: Float, sizeY: Float) {
        if (NativeBridge.setLightAreaSize(handle, index, sizeX, sizeY)) refreshStateOnly()
    }

    fun setLightPosition(index: Int, pos: FloatArray) {
        if (NativeBridge.setLightPosition(handle, index, pos[0], pos[1], pos[2])) refreshStateOnly()
    }

    fun setLightDirection(index: Int, dir: FloatArray) {
        if (NativeBridge.setLightDirection(handle, index, dir[0], dir[1], dir[2])) refreshStateOnly()
    }

    fun setLightColor(index: Int, hex: String) {
        val rgb = hexToRgb(hex)
        if (NativeBridge.setLightColor(handle, index, rgb[0], rgb[1], rgb[2])) refreshStateOnly()
    }

    fun setLightParams(index: Int, intensity: Float, range: Float, spot: Float) {
        if (NativeBridge.setLightParams(handle, index, intensity, range, spot)) refreshStateOnly()
    }

    fun toggleLightVisibility(index: Int) {
        val light = scene.lights.getOrNull(index) ?: return
        if (NativeBridge.setLightVisible(handle, index, !light.visible)) refreshStateOnly()
    }

    fun resetLights() {
        NativeBridge.resetLights(handle)
        refreshStateOnly()
        rebuildOverlays()
        rebuildView()
        showMessage("Luzes restauradas")
    }

    // ---- Objects -----------------------------------------------------------

    fun addPrimitive(type: Int) {
        NativeBridge.addPrimitive(handle, type)
        refresh()
        showMessage("${PRIMITIVE_NAMES.getOrElse(type) { "Primitiva" }} adicionado")
    }

    fun addBone(parentIndex: Int = -1, name: String = "Osso") {
        val index = NativeBridge.addBone(handle, scene.active, parentIndex, name)
        if (index >= 0) {
            refresh()
            showMessage("Osso adicionado")
        } else {
            showMessage("Selecione uma armadura primeiro")
        }
    }

    fun toggleArmaturePose() {
        val active = scene.objects.getOrNull(scene.active) ?: return
        if (NativeBridge.setArmaturePoseMode(handle, scene.active, !active.poseMode)) refresh()
    }

    fun selectBone(boneIndex: Int) {
        if (NativeBridge.selectBone(handle, boneIndex)) refresh()
    }

    fun bindActiveToArmature(armatureIndex: Int) {
        if (NativeBridge.bindObjectToArmature(handle, scene.active, armatureIndex)) refresh()
    }

    fun bindActiveToFirstArmature() {
        val armatureIndex = scene.objects.indexOfFirst { it.isArmature }
        if (armatureIndex >= 0) bindActiveToArmature(armatureIndex)
        else showMessage("Adicione uma armadura primeiro")
    }

    fun insertBoneKeyframe(boneIndex: Int, frame: Int) {
        if (NativeBridge.insertBoneKeyframe(handle, scene.active, boneIndex, frame)) {
            refresh()
            showMessage("Chave inserida no quadro $frame")
        } else {
            showMessage("Não foi possível inserir a chave neste quadro")
        }
    }

    fun createArmatureAction(name: String): Int {
        val action = NativeBridge.createArmatureAction(handle, scene.active, name)
        if (action >= 0) {
            stopAnimationPlayback()
            refresh()
            showMessage("Ação criada")
        }
        return action
    }

    fun selectArmatureAction(actionIndex: Int) {
        if (NativeBridge.setActiveArmatureAction(handle, scene.active, actionIndex)) {
            stopAnimationPlayback()
            refresh()
        }
    }

    fun setActiveBoneRotation(boneIndex: Int, rotation: FloatArray) {
        val active = scene.objects.getOrNull(scene.active) ?: return
        if (NativeBridge.setBoneTransform(
                handle, scene.active, boneIndex,
                0f, 0f, 0f, 0f, 1f, 0f,
                rotation.getOrElse(0) { 0f }, rotation.getOrElse(1) { 0f }, rotation.getOrElse(2) { 0f },
                1f, 1f, 1f
            )) refresh()
    }

    fun setCurrentFrame(frame: Int) {
        if (NativeBridge.setCurrentFrame(handle, frame)) refresh()
    }

    private fun setAnimationFrame(frame: Int) {
        if (!NativeBridge.setCurrentFrame(handle, frame)) return
        // Native document access and Compose state stay on the main thread.
        rebuildGeometry()
        refreshSceneOnly(updateUv = false)
        publish()
    }

    fun toggleAnimationPlayback() {
        val armature = scene.objects.getOrNull(scene.active)?.takeIf { it.isArmature }
            ?: scene.objects.firstOrNull { it.isArmature }
        if (armature == null || armature.activeAction !in armature.actions.indices) return
        animationPlaying = !animationPlaying
    }

    fun stopAnimationPlayback() {
        animationPlaying = false
    }

    fun advanceAnimationFrame() {
        val armature = scene.objects.getOrNull(scene.active)?.takeIf { it.isArmature }
            ?: scene.objects.firstOrNull { it.isArmature } ?: return
        if (armature.activeAction !in armature.actions.indices) return
        val next = if (armature.currentFrame >= armature.frameEnd) {
            armature.frameStart
        } else {
            armature.currentFrame + 1
        }
        setCurrentFrame(next)
    }

    fun advanceAnimationFrameAt(frame: Int) {
        setAnimationFrame(frame)
    }

    fun setActiveText(text: String, size: Float = scene.objects.getOrNull(scene.active)?.textSize ?: 1f) {
        if (NativeBridge.setObjectText(handle, scene.active, text, size)) refresh()
    }

    fun selectObject(index: Int) {
        NativeBridge.selectObject(handle, index)
        if (scene.mode == MODE_OBJECT && !sculptMode && !paintMode) {
            refreshSceneOnly()
            rebuildOverlays()
            rebuildView()
        } else {
            refresh()
        }
    }

    fun deleteObject(index: Int) {
        NativeBridge.deleteObject(handle, index)
        refresh()
        showMessage("Objeto apagado")
    }

    fun duplicateObject(index: Int) {
        NativeBridge.duplicateObject(handle, index)
        refresh()
        showMessage("Objeto duplicado")
    }

    fun toggleVisibility(index: Int) {
        NativeBridge.toggleObjectVisibility(handle, index)
        refresh()
    }

    fun setObjectColor(hex: String) {
        val rgb = hexToRgb(hex)
        NativeBridge.setObjectColor(handle, rgb[0], rgb[1], rgb[2])
        refreshGeometryOnly()
    }

    fun setMaterial(roughness: Float, metalness: Float) {
        NativeBridge.setObjectMaterial(handle, roughness, metalness)
        refreshGeometryOnly()
    }

    fun addRecentColor(hex: String) {
        val clean = hex.uppercase()
        val next = ArrayList<String>()
        next.add(clean)
        for (item in recentColors) {
            if (!item.equals(clean, ignoreCase = true)) next.add(item)
        }
        recentColors = next.take(8)
    }

    fun renameActiveObject(name: String) {
        NativeBridge.renameActiveObject(handle, name)
        refresh()
    }

    fun resetActiveTransform() {
        NativeBridge.resetActiveTransform(handle)
        refresh()
        showMessage("Transformação limpa")
    }

    // ---- Modifiers ---------------------------------------------------------

    fun addModifier(type: Int) {
        if (NativeBridge.addModifier(handle, type)) {
            refresh()
        } else {
            showMessage("Selecione um objeto primeiro")
        }
    }

    fun removeModifier(index: Int) {
        if (NativeBridge.removeModifier(handle, index)) refresh()
    }

    fun setModifierEnabled(index: Int, enabled: Boolean) {
        if (NativeBridge.setModifierEnabled(handle, index, enabled)) refresh()
    }

    fun setModifierParam(index: Int, param: Int, value: Float) {
        if (NativeBridge.setModifierParam(handle, index, param, value)) refreshGeometryOnly()
    }

    fun moveModifier(index: Int, delta: Int) {
        if (NativeBridge.moveModifier(handle, index, delta)) refresh()
    }

    fun applyModifiers() {
        if (NativeBridge.applyModifiers(handle)) {
            refresh()
            showMessage("Modificadores aplicados à malha")
        } else {
            showMessage("Nenhum modificador para aplicar")
        }
    }

    fun applyModifier(index: Int) {
        if (NativeBridge.applyModifier(handle, index)) {
            refresh()
            showMessage("Modificador aplicado")
        } else {
            showMessage("Não foi possível aplicar o modificador")
        }
    }

    fun copyModifiersToObject(target: Int) {
        if (NativeBridge.copyModifiersToObject(handle, target)) {
            refresh()
            showMessage("Pilha de modificadores copiada")
        } else {
            showMessage("Selecione o objeto de origem primeiro")
        }
    }

    fun saveModifierPreset(name: String) {
        val index = NativeBridge.saveModifierPreset(handle, name)
        if (index >= 0) {
            refresh()
            val savedName = scene.modifierPresets.getOrNull(index)?.name ?: name
            showMessage("Preset salvo: $savedName")
        } else {
            showMessage("Selecione um objeto primeiro")
        }
    }

    fun applyModifierPreset(index: Int) {
        if (NativeBridge.applyModifierPreset(handle, index)) {
            refresh()
            showMessage("Preset aplicado ao objeto ativo")
        } else {
            showMessage("Selecione um objeto primeiro")
        }
    }

    fun deleteModifierPreset(index: Int) {
        if (NativeBridge.deleteModifierPreset(handle, index)) {
            refresh()
            showMessage("Preset removido")
        } else {
            showMessage("Não foi possível remover o preset")
        }
    }

    // ---- Document and files ------------------------------------------------

    fun newDocument() {
        NativeBridge.newDocument(handle)
        currentFile = null
        loopArmed = false
        marqueeArmed = false
        bisectArmed = false
        knifeArmed = false
        cursorPickArmed = false
        refresh()
        markSaved()
        showMessage("Novo projeto")
    }

    fun setDocumentName(value: String) {
        NativeBridge.setDocumentName(handle, value)
        refreshSceneOnly()
    }

    private fun projectsDir(): File {
        val dir = File(getApplication<Application>().filesDir, "projects")
        if (!dir.exists()) dir.mkdirs()
        return dir
    }

    fun refreshProjects() {
        val files = projectsDir().listFiles { f -> f.isFile && f.name.endsWith(".caligo") } ?: emptyArray()
        projects = files.map { f ->
            ProjectInfo(f.name, f.name.removeSuffix(".caligo"), f.lastModified())
        }.sortedByDescending { it.modified }
    }

    private fun sanitizeName(raw: String): String {
        val trimmed = raw.trim()
        if (trimmed.isEmpty()) return ""
        val builder = StringBuilder()
        for (ch in trimmed) {
            when {
                ch.isLetterOrDigit() || ch == ' ' || ch == '-' || ch == '_' -> builder.append(ch)
                else -> builder.append('_')
            }
        }
        return builder.toString().trim().take(48)
    }

    fun saveProject(asNew: Boolean = false) {
        val baseName = sanitizeName(scene.name).ifEmpty { "projeto" }
        val fileName = if (!asNew && currentFile != null) currentFile!! else "$baseName.caligo"
        val file = File(projectsDir(), fileName)
        val ok = NativeBridge.saveProject(handle, file.absolutePath)
        if (ok) {
            currentFile = fileName
            markSaved()
            refreshProjects()
            showMessage("Projeto salvo: $fileName")
        } else {
            showMessage("Não foi possível salvar o projeto")
        }
    }

    fun openProject(info: ProjectInfo) {
        val file = File(projectsDir(), info.fileName)
        if (NativeBridge.loadProject(handle, file.absolutePath)) {
            currentFile = info.fileName
            loopArmed = false
            marqueeArmed = false
            bisectArmed = false
            knifeArmed = false
            cursorPickArmed = false
            refresh()
            markSaved()
            showMessage("Projeto aberto: ${info.title}")
        } else {
            showMessage("Arquivo inválido ou corrompido")
        }
    }

    fun deleteProject(info: ProjectInfo) {
        val file = File(projectsDir(), info.fileName)
        if (file.exists() && file.delete()) {
            if (currentFile == info.fileName) currentFile = null
            refreshProjects()
            showMessage("Projeto removido")
        }
    }

    fun exportModel(format: Int) {
        if (importRunning || exportRunning) {
            showMessage("Aguarde a operação atual terminar")
            return
        }
        val ext = when (format) {
            EXPORT_OBJ -> "obj"
            EXPORT_STL -> "stl"
            else -> "glb"
        }
        val app = getApplication<Application>()
        val tmp = File(app.cacheDir, "caligo_export_${System.currentTimeMillis()}.$ext")
        val baseName = sanitizeName(scene.name).ifEmpty { "modelo" }
        val display = "$baseName.$ext"
        val docHandle = handle
        exportRunning = true
        exportState = "Exportando $display"
        autosaveHandler.removeCallbacks(autosaveTask)
        val mainHandler = Handler(Looper.getMainLooper())
        Thread {
            var message = "Nada visível para exportar"
            var succeeded = false
            try {
                val ok = NativeBridge.exportModel(docHandle, tmp.absolutePath, format)
                if (ok && tmp.exists() && tmp.length() > 0L) {
                    succeeded = true
                    message = publishDownload(tmp, display, "application/octet-stream")
                }
            } catch (e: OutOfMemoryError) {
                message = "Memória insuficiente para exportar este modelo"
            } catch (e: Exception) {
                message = "Falha ao exportar: ${e.message ?: "erro desconhecido"}"
            } finally {
                tmp.delete()
            }
            val finalMessage = message
            mainHandler.post {
                exportRunning = false
                exportState = null
                if (succeeded) {
                    val nowDirty = dirty
                    if (nowDirty && !heavyScene && handle == docHandle) {
                        autosaveHandler.postDelayed(autosaveTask, 1500)
                    }
                }
                showMessage(finalMessage)
            }
        }.start()
    }

    private fun publishDownload(tmp: File, display: String, mime: String): String {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            val resolver = getApplication<Application>().contentResolver
            val values = ContentValues().apply {
                put(MediaStore.Downloads.DISPLAY_NAME, display)
                put(MediaStore.Downloads.MIME_TYPE, mime)
                put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/CaligoModeler")
                put(MediaStore.Downloads.IS_PENDING, 1)
            }
            val uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values)
                ?: throw IllegalStateException("falha ao criar arquivo")
            resolver.openOutputStream(uri)?.use { out ->
                tmp.inputStream().use { input -> input.copyTo(out) }
            } ?: throw IllegalStateException("falha ao gravar arquivo")
            val done = ContentValues().apply { put(MediaStore.Downloads.IS_PENDING, 0) }
            resolver.update(uri, done, null, null)
            "Exportado para Downloads/CaligoModeler/$display"
        } else {
            @Suppress("DEPRECATION")
            val dir = File(
                Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS),
                "CaligoModeler"
            )
            if (!dir.exists()) dir.mkdirs()
            val target = File(dir, display)
            tmp.copyTo(target, overwrite = true)
            "Exportado para ${target.absolutePath}"
        }
    }

    fun importFromUri(uri: Uri) {
        if (importRunning || exportRunning) {
            showMessage("Aguarde a operação atual terminar")
            return
        }
        val app = getApplication<Application>()
        val resolver = app.contentResolver
        var displayName = "importado"
        try {
            resolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
                if (cursor.moveToFirst()) {
                    val idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                    if (idx >= 0) displayName = cursor.getString(idx) ?: displayName
                }
            }
        } catch (e: Exception) {
            // Keep default name.
        }
        val lower = displayName.lowercase()
        val format = when {
            lower.endsWith(".obj") -> EXPORT_OBJ
            lower.endsWith(".stl") -> EXPORT_STL
            lower.endsWith(".glb") -> EXPORT_GLB
            lower.endsWith(".gltf") -> IMPORT_GLTF
            else -> -1
        }
        if (format < 0) {
            showMessage("Formato não suportado. Use .obj, .stl, .glb ou .gltf")
            return
        }
        val ext = when (format) {
            EXPORT_OBJ -> "obj"
            EXPORT_STL -> "stl"
            EXPORT_GLB -> "glb"
            else -> "gltf"
        }
        val baseName = sanitizeName(displayName.substringBeforeLast('.')).ifEmpty { "importado" }
        val tmp = File(app.cacheDir, "$baseName.$ext")
        val docHandle = handle
        importRunning = true
        importState = "Lendo $displayName"
        autosaveHandler.removeCallbacks(autosaveTask)
        val mainHandler = Handler(Looper.getMainLooper())
        Thread {
            var ok = false
            var error: String? = null
            try {
                var copied = 0L
                var nextReport = 0L
                resolver.openInputStream(uri)?.use { input ->
                    tmp.outputStream().use { output ->
                        val buffer = ByteArray(256 * 1024)
                        while (true) {
                            val read = input.read(buffer)
                            if (read < 0) break
                            copied += read
                            output.write(buffer, 0, read)
                            if (copied >= nextReport) {
                                nextReport = copied + 8L * 1024L * 1024L
                                val mb = copied / (1024L * 1024L)
                                mainHandler.post {
                                    if (importRunning) importState = "Lendo $displayName: $mb MB"
                                }
                            }
                        }
                    }
                } ?: throw IllegalStateException("Não foi possível ler o arquivo")
                mainHandler.post {
                    if (importRunning) importState = "Convertendo malha de $displayName"
                }
                ok = NativeBridge.importModel(docHandle, tmp.absolutePath, format)
                if (!ok) {
                    error = NativeBridge.getLastError(docHandle).takeIf { it.isNotBlank() }
                }
            } catch (e: OutOfMemoryError) {
                error = "Memória insuficiente para importar este modelo"
            } catch (e: Exception) {
                error = e.message ?: "erro desconhecido"
            } finally {
                tmp.delete()
            }
            val finalOk = ok
            val finalError = error
            mainHandler.post {
                if (handle == 0L || handle != docHandle) {
                    importRunning = false
                    importState = null
                    return@post
                }
                if (finalOk) {
                    try {
                        importState = "Atualizando a cena"
                        importRunning = false
                        if (pendingViewportW > 1 && pendingViewportH > 1) {
                            NativeBridge.setViewport(handle, pendingViewportW, pendingViewportH)
                            pendingViewportW = 0
                            pendingViewportH = 0
                        }
                        refresh()
                    } catch (e: Throwable) {
                        showMessage("Modelo importado, mas a cena não pôde ser exibida")
                    } finally {
                        importRunning = false
                        importState = null
                    }
                    showMessage("Modelo importado: $displayName")
                } else {
                    importRunning = false
                    importState = null
                    if (pendingViewportW > 1 && pendingViewportH > 1) {
                        NativeBridge.setViewport(handle, pendingViewportW, pendingViewportH)
                        pendingViewportW = 0
                        pendingViewportH = 0
                        rebuildView()
                    }
                    showMessage("Importação falhou: ${finalError ?: "arquivo inválido"}")
                }
            }
        }.start()
    }

    fun checkForUpdates(silent: Boolean = false) {
        if (update.checking || update.downloading) return
        update = update.copy(checking = true, error = null, status = "Verificando atualizações...")
        val mainHandler = Handler(Looper.getMainLooper())
        Thread {
            var info: UpdateInfo? = null
            var failure: String? = null
            try {
                val conn = (URL(UPDATE_MANIFEST_URL).openConnection() as HttpURLConnection).apply {
                    connectTimeout = 8000
                    readTimeout = 8000
                    instanceFollowRedirects = true
                    setRequestProperty("User-Agent", "CaligoModeler/${BuildConfig.VERSION_NAME}")
                    setRequestProperty("Accept", "application/json")
                }
                try {
                    if (conn.responseCode !in 200..299) throw IllegalStateException("HTTP ${conn.responseCode}")
                    val text = conn.inputStream.bufferedReader(Charsets.UTF_8).use { reader ->
                        val sb = StringBuilder()
                        val buf = CharArray(4096)
                        while (true) {
                            val n = reader.read(buf)
                            if (n < 0) break
                            sb.append(buf, 0, n)
                            if (sb.length > 65536) throw IllegalStateException("Resposta grande demais")
                        }
                        sb.toString()
                    }
                    val parsed = parseUpdateJson(text)
                    if (parsed == null) {
                        failure = "Resposta do servidor inválida"
                    } else if (parsed.packageName.isNotEmpty() && parsed.packageName != BuildConfig.APPLICATION_ID) {
                        failure = "O manifesto de atualização pertence a outro aplicativo"
                    } else if (!isAllowedUpdateUrl(parsed.apkUrl)) {
                        failure = "O endereço de download da atualização não é permitido"
                    } else {
                        info = parsed
                    }
                } finally {
                    conn.disconnect()
                }
            } catch (e: Exception) {
                failure = e.message ?: "sem conexão"
            }
            mainHandler.post {
                val result = info
                if (result == null) {
                    update = update.copy(
                        checking = false,
                        checked = !silent,
                        status = if (silent) "" else update.status,
                        error = if (silent) null else "Não foi possível verificar atualizações: ${failure ?: "sem conexão"}"
                    )
                } else {
                    val newer = result.versionCode > BuildConfig.VERSION_CODE
                    update = update.copy(
                        checking = false,
                        checked = true,
                        available = if (newer) result else null,
                        status = if (newer) "Atualização ${result.versionName} disponível" else "Você está na versão mais recente",
                        error = null
                    )
                    if (newer && silent) {
                        showMessage("Atualização ${result.versionName} disponível em Ajuda > Atualizações")
                    }
                }
            }
        }.start()
    }

    private fun isAllowedUpdateUrl(url: String): Boolean {
        return try {
            val parsed = URL(url)
            parsed.protocol == "https" && (
                parsed.host == "github.com" ||
                    parsed.host == "raw.githubusercontent.com" ||
                    parsed.host == "objects.githubusercontent.com"
                )
        } catch (e: Exception) {
            false
        }
    }

    private fun verifyUpdateApk(app: Application, file: File): String? {
        val pm = app.packageManager
        val archive = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            pm.getPackageArchiveInfo(file.absolutePath, PackageManager.GET_SIGNING_CERTIFICATES)
        } else {
            @Suppress("DEPRECATION")
            pm.getPackageArchiveInfo(file.absolutePath, PackageManager.GET_SIGNATURES)
        } ?: return "Pacote de atualização inválido"
        if (archive.packageName != app.packageName) return "O pacote baixado não é deste aplicativo"
        val signatures: Array<android.content.pm.Signature>? = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            val signing = archive.signingInfo
            if (signing == null) {
                null
            } else if (signing.hasMultipleSigners()) {
                signing.apkContentsSigners
            } else {
                signing.signingCertificateHistory
            }
        } else {
            @Suppress("DEPRECATION")
            archive.signatures
        }
        if (signatures == null || signatures.isEmpty()) return "Pacote de atualização sem assinatura"
        val digest = MessageDigest.getInstance("SHA-256")
        val matched = signatures.any { signature ->
            val hex = digest.digest(signature.toByteArray()).joinToString("") { "%02x".format(it) }
            digest.reset()
            hex.equals(EXPECTED_SIGNER_SHA256, ignoreCase = true)
        }
        if (!matched) return "A assinatura do pacote de atualização não confere com a Kizuri Studio"
        return null
    }

    fun downloadAndInstallUpdate() {
        val info = update.available ?: return
        if (update.downloading) return
        val app = getApplication<Application>()
        if (!isAllowedUpdateUrl(info.apkUrl)) {
            update = update.copy(error = "O endereço de download da atualização não é permitido")
            return
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O && !app.packageManager.canRequestPackageInstalls()) {
            update = update.copy(
                error = "Permita instalar aplicativos desconhecidos para o Caligo Modeler e toque em Baixar e instalar novamente."
            )
            try {
                val intent = Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES).apply {
                    data = Uri.parse("package:${app.packageName}")
                    addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                }
                app.startActivity(intent)
            } catch (e: Exception) {
                update = update.copy(
                    error = "Abra as configurações do Android e permita instalar apps desconhecidos para o Caligo Modeler."
                )
            }
            return
        }
        update = update.copy(downloading = true, progress = 0f, error = null, status = "Baixando ${info.versionName}...")
        val mainHandler = Handler(Looper.getMainLooper())
        Thread {
            var file: File? = null
            var failure: String? = null
            try {
                val dir = File(app.cacheDir, "update")
                if (!dir.exists()) dir.mkdirs()
                dir.listFiles()?.forEach { old ->
                    if (old.isFile && old.name.endsWith(".apk")) old.delete()
                }
                val safeVersion = sanitizeName(info.versionName).ifEmpty { "update" }
                val target = File(dir, "CaligoModeler-$safeVersion.apk")
                val conn = (URL(info.apkUrl).openConnection() as HttpURLConnection).apply {
                    connectTimeout = 15000
                    readTimeout = 30000
                    instanceFollowRedirects = true
                    setRequestProperty("User-Agent", "CaligoModeler/${BuildConfig.VERSION_NAME}")
                }
                try {
                    if (conn.responseCode !in 200..299) throw IllegalStateException("HTTP ${conn.responseCode}")
                    val total = conn.contentLengthLong
                    if (total > MAX_IMPORT_BYTES) throw IllegalStateException("Arquivo de atualização grande demais")
                    val digest = MessageDigest.getInstance("SHA-256")
                    var copied = 0L
                    var lastReport = 0L
                    conn.inputStream.use { input ->
                        target.outputStream().use { output ->
                            val buffer = ByteArray(128 * 1024)
                            while (true) {
                                val n = input.read(buffer)
                                if (n < 0) break
                                copied += n
                                if (copied > MAX_IMPORT_BYTES) throw IllegalStateException("Arquivo de atualização grande demais")
                                output.write(buffer, 0, n)
                                digest.update(buffer, 0, n)
                                if (copied - lastReport >= 512L * 1024L || copied == total) {
                                    lastReport = copied
                                    val progress = if (total > 0L) {
                                        (copied.toFloat() / total.toFloat()).coerceIn(0f, 1f)
                                    } else {
                                        -1f
                                    }
                                    mainHandler.post {
                                        if (update.downloading) {
                                            update = update.copy(progress = progress)
                                        }
                                    }
                                }
                            }
                        }
                    }
                    if (copied <= 0L) throw IllegalStateException("Download vazio")
                    if (info.sha256.isNotBlank()) {
                        val actual = digest.digest().joinToString("") { "%02x".format(it) }
                        if (!actual.equals(info.sha256, ignoreCase = true)) {
                            target.delete()
                            throw IllegalStateException("O arquivo baixado não confere com a verificação de integridade")
                        }
                    }
                    val verification = verifyUpdateApk(app, target)
                    if (verification != null) {
                        target.delete()
                        throw IllegalStateException(verification)
                    }
                    file = target
                } finally {
                    conn.disconnect()
                }
            } catch (e: Exception) {
                failure = e.message ?: "erro desconhecido"
            }
            mainHandler.post {
                val downloaded = file
                if (downloaded != null) {
                    update = update.copy(
                        downloading = false,
                        progress = 1f,
                        status = "Download concluído",
                        error = null
                    )
                    installApk(downloaded)
                } else {
                    update = update.copy(
                        downloading = false,
                        progress = 0f,
                        status = "",
                        error = "Falha ao baixar: ${failure ?: "erro desconhecido"}"
                    )
                }
            }
        }.start()
    }

    private fun installApk(file: File) {
        val app = getApplication<Application>()
        try {
            val uri = FileProvider.getUriForFile(app, "${app.packageName}.fileprovider", file)
            val intent = Intent(Intent.ACTION_VIEW).apply {
                setDataAndType(uri, "application/vnd.android.package-archive")
                addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK)
            }
            app.startActivity(intent)
            update = update.copy(status = "Confirme a instalação na tela do sistema")
        } catch (e: Exception) {
            update = update.copy(
                error = "Não foi possível abrir o instalador: ${e.message ?: "erro desconhecido"}"
            )
        }
    }

    fun onboardingDone(): Boolean {
        return getApplication<Application>()
            .getSharedPreferences("caligo_prefs", 0)
            .getBoolean("onboarding_done", false)
    }

    fun markOnboardingDone() {
        getApplication<Application>()
            .getSharedPreferences("caligo_prefs", 0)
            .edit()
            .putBoolean("onboarding_done", true)
            .apply()
    }

    companion object {
        private const val UPDATE_MANIFEST_URL =
            "https://raw.githubusercontent.com/KizuriStudio/releases/main/caligo-modeler/latest.json"
        private const val EXPECTED_SIGNER_SHA256 =
            "e8846c5b3d793cde469151c3fe8a2d0e670755e12a1361b6d2694637b23fe19b"
        private const val MAX_IMPORT_BYTES = 384L * 1024L * 1024L

        fun formatValue(value: Float): String {
            val rounded = Math.round(value * 100f) / 100f
            return if (abs(rounded - rounded.toInt()) < 0.0001f) rounded.toInt().toString() else rounded.toString()
        }
    }
}
