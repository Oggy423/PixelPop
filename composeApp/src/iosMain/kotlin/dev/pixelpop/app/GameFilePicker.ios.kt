package dev.pixelpop.app

import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.Button
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import platform.Foundation.NSURL
import platform.UIKit.UIApplication
import platform.UIKit.UIDocumentPickerDelegateProtocol
import platform.UIKit.UIDocumentPickerModeImport
import platform.UIKit.UIDocumentPickerViewController
import platform.UIKit.UIViewController
import platform.darwin.NSObject

private class PixelPopDocumentDelegate(private val onPicked: (PickedGame) -> Unit) : NSObject(), UIDocumentPickerDelegateProtocol {
    override fun documentPicker(controller: UIDocumentPickerViewController, didPickDocumentsAtURLs: List<*>) {
        val url = didPickDocumentsAtURLs.firstOrNull() as? NSURL ?: return
        onPicked(PickedGame(url.lastPathComponent ?: "Imported game", url.absoluteString ?: ""))
    }
}

@Composable
actual fun GameFilePicker(onPicked: (PickedGame) -> Unit) {
    val retainedDelegate = remember { mutableStateOf<PixelPopDocumentDelegate?>(null) }
    Button(onClick = {
        val pickerDelegate = PixelPopDocumentDelegate(onPicked)
        retainedDelegate.value = pickerDelegate
        val picker = UIDocumentPickerViewController(documentTypes = listOf("public.data"), inMode = UIDocumentPickerModeImport)
        picker.delegate = pickerDelegate
        val root: UIViewController? = UIApplication.sharedApplication.keyWindow?.rootViewController
        root?.presentViewController(picker, animated = true, completion = null)
    }, modifier = Modifier.fillMaxWidth()) {
        Text("＋  Add Game")
    }
}
