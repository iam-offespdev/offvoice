package com.example.offvoice.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.ui.theme.LocalCrtColors

@Composable
fun PhosphorButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    icon: ImageVector? = null,
    isPrimary: Boolean = false,
    enabled: Boolean = true,
    danger: Boolean = false
) {
    val crt = LocalCrtColors.current

    val bgColor = when {
        !enabled -> crt.console
        danger -> crt.danger.copy(alpha = 0.15f)
        isPrimary -> crt.accent.copy(alpha = 0.18f)
        else -> crt.surface2
    }

    val borderColor = when {
        !enabled -> crt.muted.copy(alpha = 0.2f)
        danger -> crt.danger
        isPrimary -> crt.accent
        else -> crt.border
    }

    val contentColor = when {
        !enabled -> crt.muted
        danger -> crt.danger
        isPrimary -> crt.accent
        else -> crt.text
    }

    Box(
        modifier = modifier
            .background(bgColor, RoundedCornerShape(10.dp))
            .border(1.dp, borderColor, RoundedCornerShape(10.dp))
            .clickable(enabled = enabled, onClick = onClick)
            .padding(vertical = 10.dp, horizontal = 14.dp),
        contentAlignment = Alignment.Center
    ) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.Center
        ) {
            if (icon != null) {
                Icon(
                    imageVector = icon,
                    contentDescription = null,
                    tint = contentColor,
                    modifier = Modifier.size(16.dp)
                )
                Spacer(modifier = Modifier.width(6.dp))
            }
            Text(
                text = text.uppercase(),
                fontSize = 12.sp,
                fontFamily = FontFamily.Monospace,
                fontWeight = FontWeight.Bold,
                color = contentColor
            )
        }
    }
}

@Composable
fun PhosphorChip(
    text: String,
    modifier: Modifier = Modifier,
    color: Color? = null
) {
    val crt = LocalCrtColors.current
    val chipColor = color ?: crt.accent

    Box(
        modifier = modifier
            .background(chipColor.copy(alpha = 0.12f), RoundedCornerShape(6.dp))
            .border(1.dp, chipColor.copy(alpha = 0.35f), RoundedCornerShape(6.dp))
            .padding(horizontal = 6.dp, vertical = 2.dp)
    ) {
        Text(
            text = text,
            fontSize = 10.sp,
            fontFamily = FontFamily.Monospace,
            fontWeight = FontWeight.SemiBold,
            color = chipColor
        )
    }
}
