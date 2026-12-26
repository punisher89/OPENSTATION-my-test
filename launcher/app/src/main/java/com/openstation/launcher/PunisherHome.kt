package com.openstation.launcher

import android.content.Context
import android.graphics.*
import android.graphics.drawable.Drawable
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.view.KeyEvent
import android.view.View
import android.view.MotionEvent
import java.text.SimpleDateFormat
import java.util.*

/** TV home. Coordinates follow the 1672 by 941 design, independent of TV density. */
internal class PunisherHome(context: Context, private val select: (Int) -> Unit) : View(context) {
    data class Tile(val name: String, val icon: Drawable, val launch: () -> Unit)
    var tiles = emptyList<Tile>()
        set(value) { field = value; invalidate() }
    var music = YmPlayerSnapshot()
        set(value) { field = value; invalidate() }
    var artwork: Bitmap? = null
        set(value) { field = value; invalidate() }
    private var cursor = 0
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)
    private val clock = SimpleDateFormat("HH:mm", Locale.ROOT)
    private val date = SimpleDateFormat("EEE, d MMMM yyyy", Locale("ru"))
    private var wifi = false
    private val icons = mutableMapOf<Int, Drawable>()
    private val red = Color.rgb(245, 12, 12)
    private val controls = listOf("Предыдущий трек", "Пуск или пауза", "Следующий трек", "Погода")

    init {
        isFocusable = true
        isClickable = true
        setOnClickListener { select(cursor) }
    }

    fun refresh() {
        if (!isShown) return
        val cm = context.getSystemService(ConnectivityManager::class.java) ?: return
        wifi = cm.getNetworkCapabilities(cm.activeNetwork)?.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) == true
        invalidate()
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_DOWN) {
            val x = event.x * 1672f / width
            val y = event.y * 941f / height
            cursor = when {
                y in 585f..750f && x in 48f..1647f ->
                    if (x < 310f) 0 else 1 + ((x - 310f) / 225f).toInt()
                y in 785f..910f && x in 989f..1247f -> 7 + ((x - 989f) / 86f).toInt().coerceAtMost(2)
                y in 350f..525f && x in 1210f..1550f -> 10
                else -> return false
            }
            invalidate()
        }
        return super.onTouchEvent(event)
    }

    override fun onKeyDown(code: Int, event: KeyEvent): Boolean {
        cursor = when (code) {
            KeyEvent.KEYCODE_DPAD_LEFT -> when (cursor) {
                0, 7, 10 -> { select(-1); return true }
                else -> cursor - 1
            }
            KeyEvent.KEYCODE_DPAD_RIGHT -> when (cursor) {
                6, 9, 10 -> { select(-2); return true }
                else -> cursor + 1
            }
            KeyEvent.KEYCODE_DPAD_DOWN -> when (cursor) {
                10 -> 5
                in 0..6 -> 8
                else -> cursor
            }
            KeyEvent.KEYCODE_DPAD_UP -> if (cursor in 7..9) 4 else 10
            else -> return super.onKeyDown(code, event)
        }
        contentDescription = if (cursor < 7) tiles.getOrNull(cursor)?.name else controls[cursor - 7]
        invalidate()
        return true
    }

    private fun Canvas.label(value: String, x: Float, y: Float, size: Float, span: Float, color: Int = Color.WHITE) {
        paint.color = color
        paint.textAlign = Paint.Align.CENTER
        paint.textSize = size
        val w = paint.measureText(value)
        if (w > span) paint.textSize *= span / w
        drawText(value, x, y - (paint.ascent() + paint.descent()) / 2, paint)
    }

    private fun Canvas.icon(id: Int, x: Int, y: Int, r: Int) {
        val d = icons.getOrPut(id) { requireNotNull(context.getDrawable(id)).mutate().apply { setTint(Color.WHITE) } }
        d.setBounds(x-r, y-r, x+r, y+r)
        d.draw(this)
    }

    private fun Canvas.panel(x: Float, y: Float, w: Float, h: Float, focused: Boolean) {
        val bounds = RectF(x-w/2, y-h/2, x+w/2, y+h/2)
        paint.color = if (focused) 0xe0700808.toInt() else 0xe4100909.toInt()
        drawRoundRect(bounds, 22f, 22f, paint)
        paint.style = Paint.Style.STROKE
        paint.strokeWidth = if (focused) 5f else 2f
        paint.color = if (focused) 0xffff6666.toInt() else 0x40ffffff
        if (focused) paint.setShadowLayer(16f, 0f, 0f, red)
        drawRoundRect(bounds, 22f, 22f, paint)
        paint.clearShadowLayer()
        paint.style = Paint.Style.FILL
    }

    override fun onDraw(c: Canvas) = with(c) {
        save()
        scale(width / 1672f, height / 941f)
        val now = Date()
        clock.timeZone = TimeZone.getDefault()
        date.timeZone = clock.timeZone
        val time = clock.format(now)
        paint.color = Color.WHITE
        drawRoundRect(40f, 25f, 102f, 70f, 14f, 14f, paint)
        paint.isFakeBoldText = true
        label("OS", 71f, 47f, 34f, 52f, Color.BLACK)
        label("OpenStation Max", 212f, 44f, 25f, 194f)
        if (wifi) icon(R.drawable.ic_hw_wifi, 1400, 40, 23)
        icon(R.drawable.ic_hw_display, 1478, 40, 20)
        label(time, 1584f, 39f, 37f, 110f)
        paint.setShadowLayer(16f, 0f, 0f, 0x99ff8888.toInt())
        label(time, 970f, 407f, 138f, 385f)
        paint.clearShadowLayer()
        paint.isFakeBoldText = false
        label(date.format(now).replaceFirstChar { it.uppercase() }, 970f, 506f, 32f, 420f)
        paint.color = 0x77ffffff
        drawRect(1210f, 367f, 1212f, 517f, paint)
        if (cursor == 10) panel(1388f, 432f, 326f, 165f, true)
        val valid = LiveOrbState.weatherValid
        icon(if (valid) SpriteIcons.weatherDrawableRes(LiveOrbState.weatherCondition) else R.drawable.ic_sp_cloud, 1294, 407, 40)
        label(if (valid) "${LiveOrbState.weatherTemp} °C" else "—", 1405f, 405f, 45f, 140f)
        label(if (valid) LiveOrbState.weatherCity else "Нет данных", 1380f, 475f, 28f, 300f)
        tiles.forEachIndexed { i, t ->
            val x = if (i == 0) 178 else 422 + (i-1)*225
            val active = i == cursor
            panel(x.toFloat(), 669f, if (i == 0) 252f else if (active) 218f else 202f, if (active) 160f else 140f, active)
            t.icon.setBounds(x-34, 613, x+34, 681)
            t.icon.draw(this)
            label(t.name, x.toFloat(), 705f, 26f, 186f)
        }
        panel(838f, 848f, 1590f, 126f, false)
        val art = artwork
        if (art != null && !art.isRecycled) drawBitmap(art, null, Rect(73,806,164,894), paint)
        else icon(R.drawable.ic_sp_note, 118, 850, 34)
        val tr = music.currentTrack
        val title = tr?.let { "${it.artists} — ${it.title}" } ?: "Музыка"
        paint.textSize = 26f
        val shown = android.text.TextUtils.ellipsize(title, android.text.TextPaint(paint), 660f, android.text.TextUtils.TruncateAt.END).toString()
        label(shown, 203f + paint.measureText(shown)/2, 834f, 26f, 660f)
        paint.color = 0x48ffffff
        drawRoundRect(203f,875f,864f,883f,4f,4f,paint)
        val duration = maxOf(music.durationMs, tr?.durationMs ?: 0L)
        paint.color = red
        if (duration > 0) drawRoundRect(203f,875f,203f + 661f*(music.positionMs.toFloat()/duration).coerceIn(0f,1f),883f,4f,4f,paint)
        if (cursor in 7..9) panel(1032f + 86f*(cursor-7),848f,76f,76f,true)
        icon(R.drawable.ic_prev,1032,848,21)
        icon(if (music.playing) R.drawable.ic_pause else R.drawable.ic_play,1118,848,27)
        icon(R.drawable.ic_next,1204,848,21)
        paint.color = red
        val phase = if (music.playing) android.os.SystemClock.uptimeMillis()/160.0 else 0.0
        repeat(23) { i ->
            val x = 1300f + i*13f
            val h = if (music.playing) 12f + 60f*kotlin.math.abs(kotlin.math.sin(i*1.7 + phase)*kotlin.math.cos(i*.5-phase*.3)).toFloat() else 5f
            drawRect(x,886f-h,x+9f,886f,paint)
        }
        if (music.playing) postInvalidateDelayed(100)
        restore()
    }
}
