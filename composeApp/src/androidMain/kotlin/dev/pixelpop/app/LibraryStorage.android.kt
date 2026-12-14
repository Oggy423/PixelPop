package dev.pixelpop.app

import android.content.Context
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.platform.LocalContext

@Composable
actual fun rememberLibraryStorage(): LibraryStorage {
    val context = LocalContext.current.applicationContext
    return remember(context) {
        val preferences = context.getSharedPreferences("pixelpop-library", Context.MODE_PRIVATE)
        LibraryStorage(
            load = { preferences.getString("games", "") ?: "" },
            save = { value -> preferences.edit().putString("games", value).apply() }
        )
    }
}
