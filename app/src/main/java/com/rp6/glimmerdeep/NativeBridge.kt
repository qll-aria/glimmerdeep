package com.rp6.glimmerdeep

import android.content.res.AssetManager
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Typeface
import java.nio.ByteBuffer
import kotlin.math.ceil

object NativeBridge {
    init {
        System.loadLibrary("glimmerdeep")
    }

    @Volatile
    var hapticsCallback: ((Int, Int) -> Unit)? = null

    @Volatile
    var hapticPatternCallback: ((Int) -> Unit)? = null

    @Volatile
    var targetFpsCallback: ((Int) -> Unit)? = null

    @Volatile
    var appAssets: AssetManager? = null

    @Volatile
    private var pixelTypeface: Typeface? = null

    private fun getPixelTypeface(): Typeface {
        pixelTypeface?.let { return it }
        val mgr = appAssets
        if (mgr != null) {
            try {
                val tf = Typeface.createFromAsset(mgr, "fonts/pixel_zh.ttf")
                pixelTypeface = tf
                return tf
            } catch (_: Throwable) {
            }
        }
        return Typeface.MONOSPACE
    }

    external fun nativeInit(assetManager: AssetManager, saveDir: String)
    external fun nativeOnSurfaceCreated()
    external fun nativeOnSurfaceChanged(width: Int, height: Int)
    external fun nativeOnDrawFrame()
    external fun nativeOnPause()
    external fun nativeOnResume()
    external fun nativeOnDestroy()

    external fun nativeOnKeyEvent(keyCode: Int, isDown: Boolean)
    external fun nativeOnAxisEvent(lx: Float, ly: Float, rx: Float, ry: Float, hatX: Float, hatY: Float, lt: Float, rt: Float)
    external fun nativeOnTouchTap(nx: Float, ny: Float, isDown: Boolean)
    external fun nativeOnMotionSensor(screenGx: Float, screenGy: Float, gyroZ: Float)

    @JvmStatic
    fun triggerHapticsFromNative(durationMs: Int, amplitude: Int) {
        hapticsCallback?.invoke(durationMs, amplitude)
    }

    @JvmStatic
    fun triggerHapticPatternFromNative(patternId: Int) {
        hapticPatternCallback?.invoke(patternId)
    }

    @JvmStatic
    fun setTargetFpsFromNative(fps: Int) {
        targetFpsCallback?.invoke(fps)
    }

    private fun packBitmapRgba(bmp: Bitmap): ByteArray {
        val w = bmp.width
        val h = bmp.height
        val buf = ByteBuffer.allocate(8 + w * h * 4)
        buf.put((w and 0xFF).toByte())
        buf.put(((w shr 8) and 0xFF).toByte())
        buf.put(((w shr 16) and 0xFF).toByte())
        buf.put(((w shr 24) and 0xFF).toByte())
        buf.put((h and 0xFF).toByte())
        buf.put(((h shr 8) and 0xFF).toByte())
        buf.put(((h shr 16) and 0xFF).toByte())
        buf.put(((h shr 24) and 0xFF).toByte())
        // Copy pixels directly after the 8-byte header (avoids a duplicate full-bitmap ByteBuffer!)
        bmp.copyPixelsToBuffer(buf)
        bmp.recycle()
        return buf.array()
    }

    /**
     * Decodes a PNG asset into raw straight-alpha RGBA8888 bytes with an 8-byte little-endian (w, h) header.
     */
    @JvmStatic
    fun loadAssetPngFromNative(assetPath: String): ByteArray? {
        val mgr = appAssets ?: return null
        return try {
            val opts = BitmapFactory.Options().apply {
                inScaled = false
                inPremultiplied = false
                inPreferredConfig = Bitmap.Config.ARGB_8888
            }
            val bmp = mgr.open(assetPath).use { stream ->
                BitmapFactory.decodeStream(stream, null, opts)
            } ?: return null
            packBitmapRgba(bmp)
        } catch (_: Throwable) {
            null
        }
    }

    /**
     * Rasterizes unified razor-sharp 12px pixel-art Chinese/English text (Fusion Pixel 12px)
     * with zero anti-aliasing and a crisp 1-pixel hard drop shadow for GL_NEAREST upscaling.
     * Header: first 8 bytes are little-endian int32 width and int32 height, followed by RGBA8888 pixels.
     */
    @JvmStatic
    fun rasterizeTextFromNative(text: String, fontSizePx: Float, bold: Boolean): ByteArray {
        val tf = getPixelTypeface()
        val nativePx = 12f
        val paint = Paint(0).apply {
            isAntiAlias = false
            isSubpixelText = false
            isFilterBitmap = false
            isDither = false
            typeface = tf
            textSize = nativePx
        }
        val fm = paint.fontMetrics
        val padL = 1
        val padT = 1
        val padR = 2
        val padB = 2
        val textW = ceil(paint.measureText(text)).toInt().coerceAtLeast(1)
        val textH = ceil(fm.descent - fm.ascent).toInt().coerceAtLeast(12)
        val w = (textW + padL + padR).coerceAtLeast(4)
        val h = (textH + padT + padB).coerceAtLeast(4)

        val bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bmp)
        canvas.drawColor(Color.TRANSPARENT)

        val baseY = padT - fm.ascent
        // Hard 1-pixel retro drop shadow (deeper contrast for bold headings)
        paint.color = if (bold) Color.argb(245, 0, 6, 18) else Color.argb(205, 0, 8, 22)
        canvas.drawText(text, (padL + 1).toFloat(), baseY + 1f, paint)
        // Crisp pixel-perfect foreground text
        paint.color = Color.WHITE
        canvas.drawText(text, padL.toFloat(), baseY, paint)

        return packBitmapRgba(bmp)
    }
}
