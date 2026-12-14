package dev.pixelpop.app

import androidx.compose.runtime.Composable

data class StoredGame(val name: String, val location: String, val system: String)

class LibraryStorage(
    val load: () -> String,
    val save: (String) -> Unit
)

@Composable
expect fun rememberLibraryStorage(): LibraryStorage

fun encodeLibrary(games: List<StoredGame>): String = games.joinToString("\n") { game ->
    listOf(game.name, game.location, game.system).joinToString("\t") { escapeField(it) }
}

fun decodeLibrary(raw: String): List<StoredGame> = raw.lineSequence().mapNotNull { line ->
    val fields = line.split("\t")
    if (fields.size != 3) null
    else StoredGame(unescapeField(fields[0]), unescapeField(fields[1]), unescapeField(fields[2]))
}.toList()

private fun escapeField(value: String): String =
    value.replace("%", "%25").replace("\t", "%09").replace("\n", "%0A")

private fun unescapeField(value: String): String =
    value.replace("%0A", "\n").replace("%09", "\t").replace("%25", "%")
