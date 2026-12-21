package com.example.offvoice.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.ui.theme.LocalCrtColors

@Composable
fun TelemetryCard(
    label: String,
    value: String,
    modifier: Modifier = Modifier,
    unit: String? = null,
    statusColor: Color? = null,
    highlight: Boolean = false
) {
    val crt = LocalCrtColors.current

    Box(
        modifier = modifier
            .background(
                if (highlight) crt.surface2 else crt.surface,
                RoundedCornerShape(10.dp)
            )
            .border(
                1.dp,
                if (highlight) crt.accent.copy(alpha = 0.4f) else crt.border,
                RoundedCornerShape(10.dp)
            )
            .padding(vertical = 8.dp, horizontal = 12.dp)
    ) {
        Column {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween,
                modifier = Modifier.fillMaxWidth()
            ) {
                Text(
                    text = label.uppercase(),
                    fontSize = 10.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.textSoft
                )
                if (statusColor != null) {
                    Box(
                        modifier = Modifier
                            .size(7.dp)
                            .background(statusColor, RoundedCornerShape(50))
                    )
                }
            }
            Spacer(modifier = Modifier.height(4.dp))
            Row(
                verticalAlignment = Alignment.Bottom
            ) {
                Text(
                    text = value,
                    fontSize = 15.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = if (highlight) crt.accent else crt.text
                )
                if (unit != null) {
                    Spacer(modifier = Modifier.width(3.dp))
                    Text(
                        text = unit,
                        fontSize = 11.sp,
                        fontFamily = FontFamily.Monospace,
                        color = crt.muted
                    )
                }
            }
        }
    }
}
