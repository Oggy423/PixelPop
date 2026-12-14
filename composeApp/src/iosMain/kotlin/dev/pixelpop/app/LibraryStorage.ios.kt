package dev.pixelpop.app

import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import platform.Foundation.NSUserDefaults

@Composable
actual fun rememberLibraryStorage(): LibraryStorage = remember {
    val defaults = NSUserDefaults.standardUserDefaults
    LibraryStorage(
        load = { defaults.stringForKey("pixelpop-library") ?: "" },
        save = { value -> defaults.setObject(value, forKey = "pixelpop-library") }
    )
}
