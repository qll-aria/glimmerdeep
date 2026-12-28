package com.rp6.glimmerdeep

import android.content.Context
import android.opengl.GLSurfaceView
import android.os.Build
import android.view.MotionEvent
import android.view.Surface
import android.view.SurfaceHolder
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class GameGLView(context: Context) : GLSurfaceView(context) {

    @Volatile
    private var desiredFps: Float = 120f

    init {
        setEGLContextClientVersion(3)
        setEGLConfigChooser(8, 8, 8, 8, 0, 0)
        preserveEGLContextOnPause = true
        setRenderer(object : Renderer {
            override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                NativeBridge.nativeOnSurfaceCreated()
            }

            override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                NativeBridge.nativeOnSurfaceChanged(width, height)
            }

            override fun onDrawFrame(gl: GL10?) {
                NativeBridge.nativeOnDrawFrame()
            }
        })
        renderMode = RENDERMODE_CONTINUOUSLY
        isFocusable = true
        isFocusableInTouchMode = true
    }

    fun applySurfaceFrameRate(fps: Int) {
        desiredFps = if (fps <= 60) 60f else 120f
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            try {
                val s = holder?.surface
                if (s != null && s.isValid) {
                    s.setFrameRate(desiredFps, Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE)
                }
            } catch (_: Throwable) {
            }
        }
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        super.surfaceCreated(holder)
        applySurfaceFrameRate(desiredFps.toInt())
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val nx = if (width > 0) event.x / width.toFloat() else 0.5f
        val ny = if (height > 0) event.y / height.toFloat() else 0.5f
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> NativeBridge.nativeOnTouchTap(nx, ny, true)
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> NativeBridge.nativeOnTouchTap(nx, ny, false)
        }
        return true
    }
}
