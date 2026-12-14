package dev.pixelpop.app

import androidx.compose.ui.window.Window
import androidx.compose.ui.window.application

fun main() = application {
    Window(
        onCloseRequest = ::exitApplication,
        title = "PixelPop"
    ) {
        App()
    }
}
