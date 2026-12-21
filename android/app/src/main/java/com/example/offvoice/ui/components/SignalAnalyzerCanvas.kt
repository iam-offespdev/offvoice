package com.example.offvoice.ui.components

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.unit.dp
import com.example.offvoice.ui.theme.LocalCrtColors
import kotlin.math.max

@Composable
fun SignalAnalyzerCanvas(
    micRms: Float,
    sampleTick: Int = 0,
    onPeakChanged: ((Float) -> Unit)? = null,
    modifier: Modifier = Modifier
) {
    val crt = LocalCrtColors.current
    val barCount = 48
    val history = remember {
        mutableStateListOf<Float>().apply {
            repeat(barCount) { add(0f) }
        }
    }
    var peakRms by remember { mutableFloatStateOf(0f) }
    val pulse = remember { Animatable(0f) }

    LaunchedEffect(micRms, sampleTick) {
        val clamped = micRms.coerceAtLeast(0f)
        if (history.size >= barCount) {
            history.removeAt(0)
        }
        history.add(clamped)
        peakRms = if (clamped >= peakRms) clamped else max(0f, peakRms * 0.96f)
        onPeakChanged?.invoke(peakRms)
        pulse.snapTo(0f)
        pulse.animateTo(1f, animationSpec = tween(durationMillis = 160))
    }

    val scaleMax = max(600f, max(peakRms * 1.15f, history.maxOrNull() ?: 0f))

    Box(
        modifier = modifier
            .fillMaxWidth()
            .height(110.dp)
            .background(crt.console, RoundedCornerShape(12.dp))
            .border(1.dp, crt.border, RoundedCornerShape(12.dp))
            .padding(horizontal = 10.dp, vertical = 12.dp)
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            val spacing = 3.dp.toPx()
            val availableWidth = size.width - (spacing * (barCount - 1))
            val barWidth = (availableWidth / barCount).coerceAtLeast(2.dp.toPx())
            val centerY = size.height / 2f
            val maxBarHeight = size.height * 0.88f
            val minBarHeight = 3.dp.toPx()

            for (i in 0 until history.size) {
                val sample = history[i]
                val norm = (sample / scaleMax).coerceIn(0f, 1f)
                val barHeight = (maxBarHeight * norm).coerceIn(minBarHeight, maxBarHeight)
                val x = i * (barWidth + spacing)
                val topY = centerY - (barHeight / 2f)

                val barColor = when {
                    norm > 0.72f -> crt.warning
                    norm > 0.35f -> crt.accent
                    sample > 10f -> crt.accent.copy(alpha = 0.55f)
                    else -> crt.accent.copy(alpha = 0.16f)
                }

                drawRoundRect(
                    color = barColor,
                    topLeft = Offset(x, topY),
                    size = Size(barWidth, barHeight),
                    cornerRadius = CornerRadius(barWidth / 2f, barWidth / 2f)
                )
            }
        }
    }
}
