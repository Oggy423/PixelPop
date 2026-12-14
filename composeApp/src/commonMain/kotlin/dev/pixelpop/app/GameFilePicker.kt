package dev.pixelpop.app

import androidx.compose.runtime.Composable

data class PickedGame(
    val name: String,
    val location: String
)

@Composable
expect fun GameFilePicker(onPicked: (PickedGame) -> Unit)
