package com.rp6.glimmerdeep

import android.app.Activity
import android.content.Context
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.os.Build
import android.os.Bundle
import android.os.VibrationEffect
import android.os.Vibrator
import android.os.VibratorManager
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.Surface
import android.view.View
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager

class MainActivity : Activity() {

    private lateinit var glView: GameGLView
    private var sensorManager: SensorManager? = null
    private var gravitySensor: Sensor? = null
    private var usingAccelFallback = false
    private var gyroSensor: Sensor? = null
    private var lpAx = 0f
    private var lpAy = 9.81f
    private var screenGx = 0f
    private var screenGy = 1f
    private var gyroZ = 0f

    private val motionListener = object : SensorEventListener {
        override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) {}

        override fun onSensorChanged(event: SensorEvent) {
            when (event.sensor.type) {
                Sensor.TYPE_GRAVITY, Sensor.TYPE_ACCELEROMETER -> {
                    val rx = event.values[0]
                    val ry = event.values[1]
                    if (usingAccelFallback) {
                        lpAx = lpAx * 0.82f + rx * 0.18f
                        lpAy = lpAy * 0.82f + ry * 0.18f
                    } else {
                        lpAx = rx
                        lpAy = ry
                    }
                    val nx = lpAx / 9.81f
                    val ny = lpAy / 9.81f
                    val rot = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                        display?.rotation ?: Surface.ROTATION_0
                    } else {
                        @Suppress("DEPRECATION")
                        windowManager.defaultDisplay?.rotation ?: Surface.ROTATION_0
                    }
                    when (rot) {
                        Surface.ROTATION_90  -> { screenGx =  ny; screenGy =  nx }
                        Surface.ROTATION_180 -> { screenGx =  nx; screenGy = -ny }
                        Surface.ROTATION_270 -> { screenGx = -ny; screenGy = -nx }
                        else                 -> { screenGx = -nx; screenGy =  ny }
                    }
                    NativeBridge.nativeOnMotionSensor(screenGx, screenGy, gyroZ)
                }
                Sensor.TYPE_GYROSCOPE -> {
                    gyroZ = event.values[2]
                    NativeBridge.nativeOnMotionSensor(screenGx, screenGy, gyroZ)
                }
            }
        }
    }
    private var lastLx = 0f
    private var lastLy = 0f
    private var lastRx = 0f
    private var lastRy = 0f
    private var lastHatX = 0f
    private var lastHatY = 0f
    private var lastLt = 0f
    private var lastRt = 0f

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            window.attributes.layoutInDisplayCutoutMode =
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        }

        requestDisplayRefreshRate(120)

        NativeBridge.appAssets = assets
        NativeBridge.hapticsCallback = { durationMs, amplitude ->
            vibrateDevice(durationMs, amplitude)
        }
        NativeBridge.hapticPatternCallback = { patternId ->
            vibratePattern(patternId)
        }
        NativeBridge.targetFpsCallback = { fps ->
            runOnUiThread {
                requestDisplayRefreshRate(fps)
                if (::glView.isInitialized) glView.applySurfaceFrameRate(fps)
            }
        }
        NativeBridge.nativeInit(assets, filesDir.absolutePath)

        glView = GameGLView(this)
        setContentView(glView)
        glView.requestFocus()
        applyImmersiveFullscreen()

        sensorManager = getSystemService(Context.SENSOR_SERVICE) as? SensorManager
        sensorManager?.let { sm ->
            val grav = sm.getDefaultSensor(Sensor.TYPE_GRAVITY)
            if (grav != null) {
                gravitySensor = grav
                usingAccelFallback = false
            } else {
                gravitySensor = sm.getDefaultSensor(Sensor.TYPE_ACCELEROMETER)
                usingAccelFallback = (gravitySensor != null)
            }
            gyroSensor = sm.getDefaultSensor(Sensor.TYPE_GYROSCOPE)
        }
    }

    private fun requestDisplayRefreshRate(targetFps: Int) {
        try {
            val disp = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) display else @Suppress("DEPRECATION") windowManager.defaultDisplay
            val modes = disp?.supportedModes ?: return
            val current = disp.mode
            val sameRes = modes.filter {
                it.physicalWidth == current.physicalWidth && it.physicalHeight == current.physicalHeight
            }
            val desired = if (targetFps <= 60) 60f else 120f
            val best = sameRes.minByOrNull { kotlin.math.abs(it.refreshRate - desired) }
                ?: sameRes.maxByOrNull { it.refreshRate }
            if (best != null) {
                val lp = window.attributes
                lp.preferredDisplayModeId = best.modeId
                window.attributes = lp
            }
        } catch (_: Throwable) {
        }
    }

    private fun applyImmersiveFullscreen() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(false)
            window.insetsController?.let { controller ->
                controller.hide(WindowInsets.Type.statusBars() or WindowInsets.Type.navigationBars())
                controller.systemBarsBehavior =
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            }
        } else {
            @Suppress("DEPRECATION")
            window.decorView.systemUiVisibility = (
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    or View.SYSTEM_UI_FLAG_FULLSCREEN
                    or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    or View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                )
        }
    }

    private fun dispatchVibrationEffect(effect: VibrationEffect) {
        try {
            var vibrated = false
            // Prefer Retroid Pocket built-in controller vibrator if present
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                for (id in InputDevice.getDeviceIds()) {
                    val dev = InputDevice.getDevice(id) ?: continue
                    val sources = dev.sources
                    val isPad = (sources and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD ||
                        (sources and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                    if (isPad) {
                        val vm = dev.vibratorManager
                        if (vm.vibratorIds.isNotEmpty()) {
                            vm.defaultVibrator.vibrate(effect)
                            vibrated = true
                            break
                        }
                    }
                }
            }
            if (!vibrated) {
                val vib: Vibrator? = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                    val vm = getSystemService(Context.VIBRATOR_MANAGER_SERVICE) as? VibratorManager
                    vm?.defaultVibrator
                } else {
                    @Suppress("DEPRECATION")
                    getSystemService(Context.VIBRATOR_SERVICE) as? Vibrator
                }
                if (vib?.hasVibrator() == true) {
                    vib.vibrate(effect)
                }
            }
        } catch (_: Throwable) {
        }
    }

    private fun vibrateDevice(durationMs: Int, amplitude: Int) {
        val dur = durationMs.coerceIn(8, 250).toLong()
        val amp = amplitude.coerceIn(1, 255)
        dispatchVibrationEffect(VibrationEffect.createOneShot(dur, amp))
    }

    private fun vibratePattern(patternId: Int) {
        val (timings, amps) = when (patternId) {
            0 -> longArrayOf(18, 20, 32) to intArrayOf(220, 0, 145)                       // ParrySnap
            1 -> longArrayOf(32, 16, 52, 34) to intArrayOf(245, 70, 185, 70)              // SlamHeavy
            2 -> longArrayOf(24, 16, 40, 20, 48) to intArrayOf(220, 45, 240, 60, 110)     // WallBreak
            3 -> longArrayOf(40, 32, 48, 26, 80, 48) to intArrayOf(75, 130, 185, 35, 245, 95) // AbilityUnlock
            4 -> longArrayOf(12, 18, 12) to intArrayOf(50, 0, 88)                         // HealPulse
            5 -> longArrayOf(18, 16, 40) to intArrayOf(110, 0, 178)                       // HealComplete
            6 -> longArrayOf(14, 10, 18) to intArrayOf(118, 35, 72)                       // SprintStart
            7 -> longArrayOf(36, 22, 50, 22, 38) to intArrayOf(240, 35, 210, 30, 115)     // BossStagger
            8 -> longArrayOf(28, 18, 72, 44) to intArrayOf(185, 0, 255, 110)              // ReviveBurst
            else -> return
        }
        dispatchVibrationEffect(VibrationEffect.createWaveform(timings, amps, -1))
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) {
            applyImmersiveFullscreen()
            glView.requestFocus()
        }
    }

    override fun onResume() {
        super.onResume()
        glView.onResume()
        NativeBridge.nativeOnResume()
        applyImmersiveFullscreen()
        sensorManager?.let { sm ->
            gravitySensor?.let { sm.registerListener(motionListener, it, SensorManager.SENSOR_DELAY_GAME) }
            gyroSensor?.let { sm.registerListener(motionListener, it, SensorManager.SENSOR_DELAY_GAME) }
        }
    }

    override fun onPause() {
        sensorManager?.unregisterListener(motionListener)
        glView.onPause()
        NativeBridge.nativeOnPause()
        super.onPause()
    }

    override fun onDestroy() {
        sensorManager?.unregisterListener(motionListener)
        NativeBridge.hapticsCallback = null
        NativeBridge.hapticPatternCallback = null
        NativeBridge.targetFpsCallback = null
        NativeBridge.appAssets = null
        NativeBridge.nativeOnDestroy()
        super.onDestroy()
    }

    private fun isHandledKey(keyCode: Int): Boolean {
        return when (keyCode) {
            KeyEvent.KEYCODE_BUTTON_A,
            KeyEvent.KEYCODE_BUTTON_B,
            KeyEvent.KEYCODE_BUTTON_X,
            KeyEvent.KEYCODE_BUTTON_Y,
            KeyEvent.KEYCODE_BUTTON_L1,
            KeyEvent.KEYCODE_BUTTON_R1,
            KeyEvent.KEYCODE_BUTTON_L2,
            KeyEvent.KEYCODE_BUTTON_R2,
            KeyEvent.KEYCODE_BUTTON_START,
            KeyEvent.KEYCODE_BUTTON_SELECT,
            KeyEvent.KEYCODE_BUTTON_THUMBL,
            KeyEvent.KEYCODE_BUTTON_THUMBR,
            KeyEvent.KEYCODE_DPAD_LEFT,
            KeyEvent.KEYCODE_DPAD_RIGHT,
            KeyEvent.KEYCODE_DPAD_UP,
            KeyEvent.KEYCODE_DPAD_DOWN,
            KeyEvent.KEYCODE_DPAD_CENTER,
            KeyEvent.KEYCODE_BACK,
            KeyEvent.KEYCODE_W, KeyEvent.KEYCODE_A, KeyEvent.KEYCODE_S, KeyEvent.KEYCODE_D,
            KeyEvent.KEYCODE_Q, KeyEvent.KEYCODE_E,
            KeyEvent.KEYCODE_J, KeyEvent.KEYCODE_K, KeyEvent.KEYCODE_L, KeyEvent.KEYCODE_I,
            KeyEvent.KEYCODE_U, KeyEvent.KEYCODE_SPACE, KeyEvent.KEYCODE_SHIFT_LEFT,
            KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_ESCAPE, KeyEvent.KEYCODE_M -> true
            else -> false
        }
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (isHandledKey(event.keyCode)) {
            if (event.repeatCount == 0) {
                when (event.action) {
                    KeyEvent.ACTION_DOWN -> NativeBridge.nativeOnKeyEvent(event.keyCode, true)
                    KeyEvent.ACTION_UP -> NativeBridge.nativeOnKeyEvent(event.keyCode, false)
                }
            }
            return true
        }
        return super.dispatchKeyEvent(event)
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        val isJoystick = (event.source and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK ||
            (event.source and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
        if (isJoystick && event.action == MotionEvent.ACTION_MOVE) {
            lastLx = applyDeadzone(event.getAxisValue(MotionEvent.AXIS_X), 0.16f)
            lastLy = applyDeadzone(event.getAxisValue(MotionEvent.AXIS_Y), 0.16f)
            lastRx = applyDeadzone(event.getAxisValue(MotionEvent.AXIS_Z), 0.20f)
            lastRy = applyDeadzone(event.getAxisValue(MotionEvent.AXIS_RZ), 0.20f)
            lastHatX = event.getAxisValue(MotionEvent.AXIS_HAT_X)
            lastHatY = event.getAxisValue(MotionEvent.AXIS_HAT_Y)
            lastLt = maxOf(
                event.getAxisValue(MotionEvent.AXIS_LTRIGGER),
                event.getAxisValue(MotionEvent.AXIS_BRAKE)
            )
            lastRt = maxOf(
                event.getAxisValue(MotionEvent.AXIS_RTRIGGER),
                event.getAxisValue(MotionEvent.AXIS_GAS)
            )
            NativeBridge.nativeOnAxisEvent(lastLx, lastLy, lastRx, lastRy, lastHatX, lastHatY, lastLt, lastRt)
            return true
        }
        return super.onGenericMotionEvent(event)
    }

    private fun applyDeadzone(v: Float, dz: Float): Float {
        if (kotlin.math.abs(v) < dz) return 0f
        val sign = if (v > 0f) 1f else -1f
        return sign * ((kotlin.math.abs(v) - dz) / (1f - dz)).coerceIn(0f, 1f)
    }
}
