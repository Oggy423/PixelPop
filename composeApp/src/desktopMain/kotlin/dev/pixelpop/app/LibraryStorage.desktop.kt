package dev.pixelpop.app

import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import java.io.File

@Composable
actual fun rememberLibraryStorage(): LibraryStorage = remember {
    val file = File(System.getProperty("user.home"), ".pixelpop/library.txt")
    LibraryStorage(
        load = { if (file.exists()) file.readText() else "" },
        save = { value ->
            file.parentFile?.mkdirs()
            file.writeText(value)
        }
    )
}
