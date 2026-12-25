// The computer's QR code, by the camera or from a picture (a screenshot somebody sent): both give the link's text, the
// engine reads it (libyremote proto/invite.h).
package best.yai.yremote

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.PickVisualMediaRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.Preview
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.view.PreviewView
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.NoPhotography
import androidx.compose.material.icons.outlined.Photo
import androidx.compose.material3.Button
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.core.content.ContextCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LifecycleEventEffect
import androidx.lifecycle.compose.LocalLifecycleOwner
import best.yai.yremote.screen.quietly
import com.google.zxing.BinaryBitmap
import com.google.zxing.DecodeHintType
import com.google.zxing.LuminanceSource
import com.google.zxing.PlanarYUVLuminanceSource
import com.google.zxing.RGBLuminanceSource
import com.google.zxing.common.HybridBinarizer
import com.google.zxing.qrcode.QRCodeReader
import java.util.concurrent.Executors
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** The QR code's text in it; null: none. */
private fun read(s: LuminanceSource, hard: Boolean): String? {
    val hints = if (hard) mapOf(DecodeHintType.TRY_HARDER to true) else null
    fun of(x: LuminanceSource) = runCatching { QRCodeReader().decode(BinaryBitmap(HybridBinarizer(x)), hints).text }.getOrNull()
    return of(s) ?: if (hard) of(s.invert()) else null
}

private fun read(u: Uri): String? = runCatching {
    val size = BitmapFactory.Options().apply { inJustDecodeBounds = true }
    app.contentResolver.openInputStream(u).use { BitmapFactory.decodeStream(it, null, size) }
    var k = 1
    while (size.outWidth / k > 2400 || size.outHeight / k > 2400) k *= 2
    val b = app.contentResolver.openInputStream(u).use { BitmapFactory.decodeStream(it, null, BitmapFactory.Options().apply { inSampleSize = k; inPreferredConfig = Bitmap.Config.ARGB_8888 }) } ?: return null
    val px = IntArray(b.width * b.height)
    b.getPixels(px, 0, b.width, 0, 0, b.width, b.height)
    read(RGBLuminanceSource(b.width, b.height, px), true)
}.getOrNull()

@Composable
fun ScanPage(back: () -> Unit) {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()
    val camera = remember { ctx.packageManager.hasSystemFeature(PackageManager.FEATURE_CAMERA_ANY) }
    fun allowed() = ContextCompat.checkSelfPermission(ctx, Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED
    var granted by remember { mutableStateOf(allowed()) }
    var refused by remember { mutableStateOf(false) }
    var said by remember { mutableStateOf("") }
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { granted = it; refused = !it }
    LaunchedEffect(Unit) { if (camera && !granted) ask.launch(Manifest.permission.CAMERA) }
    LifecycleEventEffect(Lifecycle.Event.ON_RESUME) { granted = allowed() }      // (back from the system's settings)

    fun found(text: String): Boolean {
        val v = invite(text)
        if (v == null) { said = w(R.string.scan_not_ours); return false }
        router.page = null
        router.open(v)
        return true
    }
    val pick = rememberLauncherForActivityResult(ActivityResultContracts.PickVisualMedia()) { u ->
        if (u != null) scope.launch {
            val t = withContext(Dispatchers.Default) { read(u) }
            if (t == null) router.say = w(R.string.scan_none) else if (!found(t)) router.say = w(R.string.scan_not_ours)
        }
    }
    Page(w(R.string.scan), back, {
        IconButton({ pick.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly)) }, Modifier.testTag("photo")) { Icon(Icons.Outlined.Photo, w(R.string.scan_photo)) }
    }) { pad ->
        Box(Modifier.padding(pad).fillMaxSize(), Alignment.Center) {
            when {
                !camera -> Empty(Icons.Outlined.NoPhotography, w(R.string.scan_no_camera))
                granted -> {
                    Camera(::found)
                    Column(Modifier.align(Alignment.BottomCenter).padding(28.dp).clip(RoundedCornerShape(14.dp)).background(Color.Black.copy(alpha = 0.6f)).padding(14.dp),
                        Arrangement.spacedBy(4.dp), Alignment.CenterHorizontally) {
                        Text(said.ifEmpty { w(R.string.scan_hint) }, color = Color.White, style = MaterialTheme.typography.titleSmall, textAlign = TextAlign.Center)
                        Text(w(R.string.scan_where), color = Color.White.copy(alpha = 0.8f), style = MaterialTheme.typography.bodySmall, textAlign = TextAlign.Center)
                    }
                }
                refused -> Empty(Icons.Outlined.NoPhotography, w(R.string.scan_denied)) {
                    Button({ ctx.startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", ctx.packageName, null))) }) { Text(w(R.string.open_settings)) }
                }
            }
        }
    }
}

/** The back camera's preview, each frame's brightness read for a QR code; found(text) true: that was it, no more are read. */
@Composable
private fun Camera(found: (String) -> Boolean) {
    val ctx = LocalContext.current
    val owner = LocalLifecycleOwner.current
    val view = remember { PreviewView(ctx) }
    DisposableEffect(Unit) {
        val main = Handler(Looper.getMainLooper())
        val worker = Executors.newSingleThreadExecutor()
        val future = ProcessCameraProvider.getInstance(ctx)
        var over = false
        future.addListener({
            val analysis = ImageAnalysis.Builder().setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST).build()
            analysis.setAnalyzer(worker) { img ->
                img.use {
                    if (over) return@setAnalyzer
                    val y = img.planes[0]
                    val data = ByteArray(y.buffer.remaining()).also { y.buffer.get(it) }
                    val t = read(PlanarYUVLuminanceSource(data, y.rowStride, img.height, 0, 0, img.width, img.height, false), false)
                    if (t != null) main.post { if (!over && found(t)) over = true }
                }
            }
            val preview = Preview.Builder().build().also { it.surfaceProvider = view.surfaceProvider }
            quietly {
                val p = future.get()
                p.unbindAll()
                p.bindToLifecycle(owner, if (p.hasCamera(CameraSelector.DEFAULT_BACK_CAMERA)) CameraSelector.DEFAULT_BACK_CAMERA else CameraSelector.DEFAULT_FRONT_CAMERA, preview, analysis)
            }
        }, ContextCompat.getMainExecutor(ctx))
        onDispose {
            over = true
            future.addListener({ quietly { future.get().unbindAll() } }, ContextCompat.getMainExecutor(ctx))
            worker.shutdown()
        }
    }
    AndroidView({ view }, Modifier.fillMaxSize())
}
