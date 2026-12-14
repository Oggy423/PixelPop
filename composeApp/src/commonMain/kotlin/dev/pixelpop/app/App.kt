package dev.pixelpop.app

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

private val Ink = Color(0xFF0B0910)
private val Panel = Color(0xFF17121F)
private val Raised = Color(0xFF241A32)
private val Purple = Color(0xFF9B68F5)
private val Lilac = Color(0xFFD9C4FF)
private val White = Color(0xFFF7F2FF)
private val Muted = Color(0xFFA99DB8)
private val Formats = setOf("gb","gbc","gba","nes","fds","sfc","smc","n64","z64","v64","nds","3ds","cia","gcm","iso")

@Composable
fun App() {
    val storage = rememberLibraryStorage()
    val games = remember(storage) { mutableStateListOf<StoredGame>().apply { addAll(decodeLibrary(storage.load())) } }
    var page by remember { mutableStateOf("Library") }
    var query by remember { mutableStateOf("") }
    var note by remember { mutableStateOf("Your collection starts here.") }
    var selected by remember { mutableStateOf<StoredGame?>(null) }

    MaterialTheme(colorScheme = darkColorScheme(primary = Purple, background = Ink, surface = Panel, onBackground = White, onSurface = White)) {
        Surface(Modifier.fillMaxSize(), color = Ink) {
            Column(Modifier.fillMaxSize().padding(horizontal = 22.dp, vertical = 18.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.size(42.dp).background(Brush.linearGradient(listOf(Purple, Color(0xFF5E35B1))), RoundedCornerShape(14.dp)), contentAlignment = Alignment.Center) {
                        Text("P", color = White, fontSize = 25.sp, fontWeight = FontWeight.Black)
                    }
                    Spacer(Modifier.width(12.dp))
                    Column {
                        Text("PixelPop", color = White, fontSize = 25.sp, fontWeight = FontWeight.Bold)
                        Text("YOUR GAMES. ONE HOME.", color = Muted, fontSize = 9.sp, letterSpacing = 2.sp)
                    }
                    Spacer(Modifier.weight(1f))
                    Text("BETA", color = Lilac, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                }
                Spacer(Modifier.height(22.dp))
                Row(Modifier.fillMaxWidth().background(Panel, RoundedCornerShape(18.dp)).padding(5.dp), horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    listOf("Library", "Systems", "Settings").forEach { tab ->
                        Box(Modifier.weight(1f).background(if (page == tab) Raised else Color.Transparent, RoundedCornerShape(14.dp)).clickable { page = tab }.padding(vertical = 12.dp), contentAlignment = Alignment.Center) {
                            Text(tab, color = if (page == tab) Lilac else Muted, fontWeight = if (page == tab) FontWeight.Bold else FontWeight.Medium)
                        }
                    }
                }
                Spacer(Modifier.height(20.dp))
                when (page) {
                    "Library" -> Column(Modifier.weight(1f)) {
                        Text("Your library", color = White, fontSize = 27.sp, fontWeight = FontWeight.Bold)
                        Text("Every adventure, neatly in one place.", color = Muted, fontSize = 13.sp)
                        Spacer(Modifier.height(15.dp))
                        OutlinedTextField(value = query, onValueChange = { query = it }, modifier = Modifier.fillMaxWidth(), singleLine = true, placeholder = { Text("Search your games…", color = Muted) }, shape = RoundedCornerShape(15.dp))
                        Spacer(Modifier.height(11.dp))
                        GameFilePicker { picked ->
                            val ext = picked.name.substringAfterLast('.', "").lowercase()
                            if (ext !in Formats) note = "Unsupported file extension: .$ext"
                            else if (games.any { it.location == picked.location }) note = "That game is already in your library."
                            else {
                                games.add(StoredGame(picked.name.substringBeforeLast('.', picked.name), picked.location, systemFor(ext)))
                                storage.save(encodeLibrary(games))
                                note = "Added ${picked.name}."
                            }
                        }
                        Text(note, color = Muted, fontSize = 11.sp, modifier = Modifier.padding(top = 7.dp))
                        Spacer(Modifier.height(10.dp))
                        if (games.isEmpty()) {
                            Column(Modifier.fillMaxWidth().background(Brush.linearGradient(listOf(Color(0xFF241832), Color(0xFF15101D))), RoundedCornerShape(22.dp)).padding(22.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                                Text("✦", color = Lilac, fontSize = 38.sp)
                                Text("A new adventure awaits", color = White, fontSize = 18.sp, fontWeight = FontWeight.Bold)
                                Text("Import a game file you own to add it to PixelPop.", color = Muted, fontSize = 12.sp)
                            }
                        } else {
                            LazyColumn(verticalArrangement = Arrangement.spacedBy(9.dp)) {
                                items(games.filter { it.name.contains(query, ignoreCase = true) }) { game ->
                                    Card(Modifier.fillMaxWidth().clickable { selected = game }, colors = CardDefaults.cardColors(containerColor = Panel), shape = RoundedCornerShape(17.dp)) {
                                        Row(Modifier.padding(13.dp), verticalAlignment = Alignment.CenterVertically) {
                                            Box(Modifier.size(48.dp).background(Brush.linearGradient(listOf(Purple, Color(0xFF36224D))), RoundedCornerShape(13.dp)), contentAlignment = Alignment.Center) {
                                                Text(game.system.take(2).uppercase(), color = White, fontWeight = FontWeight.Bold)
                                            }
                                            Spacer(Modifier.width(12.dp))
                                            Column(Modifier.weight(1f)) {
                                                Text(game.name, color = White, fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                                Text(game.system, color = Muted, fontSize = 11.sp)
                                            }
                                            Text("›", color = Lilac, fontSize = 25.sp)
                                        }
                                    }
                                }
                            }
                        }
                        selected?.let { game ->
                            Card(colors = CardDefaults.cardColors(containerColor = Raised), shape = RoundedCornerShape(16.dp), modifier = Modifier.padding(top = 10.dp)) {
                                Column(Modifier.padding(14.dp)) {
                                    Text(game.name, color = White, fontWeight = FontWeight.Bold)
                                    Text(game.system, color = Muted, fontSize = 12.sp)
                                    Text("Imported successfully. Emulator playback is not connected in this prototype yet.", color = Lilac, fontSize = 12.sp, modifier = Modifier.padding(vertical = 8.dp))
                                    TextButton(onClick = { selected = null }) { Text("Close") }
                                }
                            }
                        }
                    }
                    "Systems" -> Column(Modifier.weight(1f)) {
                        Text("Systems", color = White, fontSize = 27.sp, fontWeight = FontWeight.Bold)
                        Text("Recognized game-file formats", color = Muted, fontSize = 13.sp)
                        Spacer(Modifier.height(12.dp))
                        listOf("Game Boy / Color" to ".gb · .gbc", "Game Boy Advance" to ".gba", "NES / Famicom" to ".nes · .fds", "Super Nintendo" to ".sfc · .smc", "Nintendo 64" to ".n64 · .z64 · .v64", "Nintendo DS" to ".nds", "Nintendo 3DS" to ".3ds · .cia", "GameCube / Wii" to ".gcm · .iso").forEach { (name, ext) ->
                            Card(Modifier.fillMaxWidth().padding(bottom = 8.dp), colors = CardDefaults.cardColors(containerColor = Panel), shape = RoundedCornerShape(14.dp)) {
                                Column(Modifier.padding(14.dp)) {
                                    Text(name, color = White, fontWeight = FontWeight.SemiBold)
                                    Text(ext, color = Muted, fontSize = 11.sp)
                                }
                            }
                        }
                        Text("File recognition only. Actual emulation requires separately integrated cores.", color = Lilac, fontSize = 11.sp)
                    }
                    else -> Column(Modifier.weight(1f)) {
                        Text("Settings", color = White, fontSize = 27.sp, fontWeight = FontWeight.Bold)
                        Spacer(Modifier.height(12.dp))
                        listOf("Appearance     Midnight purple", "Library             Local device files", "Build                Cross-platform prototype", "Privacy             No account required").forEach { line ->
                            Card(Modifier.fillMaxWidth().padding(bottom = 8.dp), colors = CardDefaults.cardColors(containerColor = Panel), shape = RoundedCornerShape(14.dp)) {
                                Text(line, color = White, modifier = Modifier.padding(15.dp))
                            }
                        }
                    }
                }
                Spacer(Modifier.height(12.dp))
                Text("PIXELPOP  •  OPEN SOURCE  •  BRING YOUR OWN GAMES", color = Color(0xFF786C86), fontSize = 9.sp)
            }
        }
    }
}

private fun systemFor(ext: String): String = when (ext) {
    "gb", "gbc" -> "Game Boy"
    "gba" -> "Game Boy Advance"
    "nes", "fds" -> "NES"
    "sfc", "smc" -> "Super Nintendo"
    "n64", "z64", "v64" -> "Nintendo 64"
    "nds" -> "Nintendo DS"
    "3ds", "cia" -> "Nintendo 3DS"
    "gcm", "iso" -> "GameCube / Wii"
    else -> "Unknown system"
}
