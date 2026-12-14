package dev.pixelpop.app

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

private val PopBackground = Color(0xFF120D1D)
private val PopSurface = Color(0xFF241A32)
private val PopPurple = Color(0xFF8952C9)
private val PopText = Color(0xFFF7F1FF)
private val PopMuted = Color(0xFFBDAFCB)

@Composable
fun App() {
    var page by remember { mutableStateOf("Home") }

    MaterialTheme(
        colorScheme = darkColorScheme(
            primary = PopPurple,
            background = PopBackground,
            surface = PopSurface,
            onBackground = PopText,
            onSurface = PopText
        )
    ) {
        Surface(modifier = Modifier.fillMaxSize(), color = PopBackground) {
            Column(Modifier.fillMaxSize().padding(24.dp)) {
                Text("PixelPop", fontSize = 30.sp, color = PopText)
                Text("YOUR GAME UNIVERSE", fontSize = 11.sp, color = PopMuted)
                Spacer(Modifier.height(24.dp))

                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    listOf("Home", "Library", "Settings").forEach { item ->
                        Button(
                            onClick = { page = item },
                            colors = ButtonDefaults.buttonColors(
                                containerColor = if (page == item) PopPurple else PopSurface
                            )
                        ) {
                            Text(item)
                        }
                    }
                }

                Spacer(Modifier.height(24.dp))
                when (page) {
                    "Home" -> HomePage(onOpenLibrary = { page = "Library" })
                    "Library" -> LibraryPage()
                    else -> SettingsPage()
                }
            }
        }
    }
}

@Composable
private fun HomePage(onOpenLibrary: () -> Unit) {
    Column(
        Modifier.fillMaxWidth().background(PopSurface, RoundedCornerShape(20.dp)).padding(22.dp)
    ) {
        Text("WELCOME BACK", color = Color(0xFFC69AFF), fontSize = 12.sp)
        Spacer(Modifier.height(8.dp))
        Text("Ready to play?", color = PopText, fontSize = 28.sp)
        Spacer(Modifier.height(8.dp))
        Text("Your adventures, all in one place.", color = PopMuted)
        Spacer(Modifier.height(20.dp))
        Button(onClick = onOpenLibrary) { Text("OPEN GAME LIBRARY") }
    }
}

@Composable
private fun LibraryPage() {
    Column {
        Text("Your library", color = PopText, fontSize = 24.sp)
        Spacer(Modifier.height(12.dp))
        Text("No games added yet.", color = PopMuted)
        Spacer(Modifier.height(6.dp))
        Text("Game importing and emulator support are planned for later milestones.", color = PopMuted)
    }
}

@Composable
private fun SettingsPage() {
    Column {
        Text("Settings", color = PopText, fontSize = 24.sp)
        Spacer(Modifier.height(12.dp))
        Text("Appearance: Dark Purple", color = PopMuted)
        Text("Build: Early development preview", color = PopMuted)
    }
}
