package dev.pixelpop.app

import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.Button
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import java.awt.FileDialog
import java.awt.Frame

@Composable
actual fun GameFilePicker(onPicked: (PickedGame) -> Unit) {
    Button(onClick = {
        val dialog = FileDialog(null as Frame?, "Choose a game file", FileDialog.LOAD)
        dialog.isVisible = true
        val file = dialog.file
        val directory = dialog.directory
        if (file != null && directory != null) onPicked(PickedGame(file, directory + file))
        dialog.dispose()
    }, modifier = Modifier.fillMaxWidth()) {
        Text("＋  Add Game")
    }
}
