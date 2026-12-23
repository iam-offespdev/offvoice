package com.example.offvoice

import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.viewModels
import androidx.compose.foundation.layout.*
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.AutoAwesome
import androidx.compose.material.icons.filled.Dashboard
import androidx.compose.material.icons.filled.GraphicEq
import androidx.compose.material.icons.filled.List
import androidx.compose.material.icons.filled.Router
import androidx.compose.material.icons.filled.Wifi
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.currentBackStackEntryAsState
import androidx.navigation.compose.rememberNavController
import com.example.offvoice.data.model.CommandItem
import com.example.offvoice.data.pref.AppPreferences
import com.example.offvoice.data.repository.AppRepository
import com.example.offvoice.ui.MainViewModel
import com.example.offvoice.ui.components.CommandEditorBottomSheet
import com.example.offvoice.ui.components.ConnectionSettingsSheet
import com.example.offvoice.ui.components.TopConnectionBar
import com.example.offvoice.ui.screens.AudioSettingsScreen
import com.example.offvoice.ui.screens.DashboardScreen
import com.example.offvoice.ui.screens.EspNowNodesScreen
import com.example.offvoice.ui.screens.LiveEventsScreen
import com.example.offvoice.ui.screens.WifiPinoutScreen
import com.example.offvoice.ui.screens.WledScreen
import com.example.offvoice.ui.theme.LocalCrtColors
import com.example.offvoice.ui.theme.OffvoiceCrtTheme

sealed class NavTab(val route: String, val title: String, val icon: ImageVector) {
    object Dashboard : NavTab("dashboard", "Home", Icons.Default.Dashboard)
    object Wled : NavTab("wled", "WLED", Icons.Default.AutoAwesome)
    object Nodes : NavTab("nodes", "Nodes", Icons.Default.Router)
    object Audio : NavTab("audio", "Audio", Icons.Default.GraphicEq)
    object Wifi : NavTab("wifi", "Wi-Fi", Icons.Default.Wifi)
    object Events : NavTab("events", "Feed", Icons.Default.List)
}

class MainActivity : ComponentActivity() {

    private val preferences by lazy { AppPreferences(applicationContext) }
    private val repository by lazy { AppRepository(applicationContext, preferences) }
    private val viewModel: MainViewModel by viewModels { MainViewModel.Factory(repository) }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()

        setContent {
            val crtTheme by viewModel.crtTheme.collectAsState()

            OffvoiceCrtTheme(theme = crtTheme) {
                MainAppScreen(viewModel = viewModel)
            }
        }
    }

    override fun onStart() {
        super.onStart()
        viewModel.setAppForeground(true)
    }

    override fun onStop() {
        viewModel.setAppForeground(false)
        super.onStop()
    }
}

@Composable
fun MainAppScreen(viewModel: MainViewModel) {
    val crt = LocalCrtColors.current
    val navController = rememberNavController()

    val connectionMode by viewModel.connectionMode.collectAsState()
    val baseUrl by viewModel.deviceBaseUrl.collectAsState()
    val savedLanIps by viewModel.savedLanIps.collectAsState()
    val crtTheme by viewModel.crtTheme.collectAsState()

    val isConnected by viewModel.isConnected.collectAsState()
    val status by viewModel.status.collectAsState()
    val lastLatencyMs by viewModel.lastLatencyMs.collectAsState()
    val userMsg by viewModel.userMessage.collectAsState()
    val showRebootDialog by viewModel.showRebootDialog.collectAsState()

    var showConnectionSheet by remember { mutableStateOf(false) }

    // Command Editor Sheet State
    var showCommandEditorSheet by remember { mutableStateOf(false) }
    var editingCommand by remember { mutableStateOf<CommandItem?>(null) }

    // Show Toast feedback immediately by cancelling any queued Toast
    val context = androidx.compose.ui.platform.LocalContext.current
    var currentToast by remember { mutableStateOf<Toast?>(null) }
    LaunchedEffect(userMsg) {
        userMsg?.let { msg ->
            currentToast?.cancel()
            val toast = Toast.makeText(context, msg, Toast.LENGTH_SHORT)
            currentToast = toast
            toast.show()
            viewModel.clearUserMessage()
        }
    }

    val tabs = listOf(
        NavTab.Dashboard,
        NavTab.Wled,
        NavTab.Nodes,
        NavTab.Audio,
        NavTab.Wifi,
        NavTab.Events
    )

    Scaffold(
        topBar = {
            TopConnectionBar(
                mode = connectionMode,
                baseUrl = baseUrl,
                isConnected = isConnected,
                status = status,
                latencyMs = lastLatencyMs,
                onOpenSheet = { showConnectionSheet = true },
            )
        },
        bottomBar = {
            val navBackStackEntry by navController.currentBackStackEntryAsState()
            val currentRoute = navBackStackEntry?.destination?.route

            LaunchedEffect(currentRoute) {
                currentRoute?.let { viewModel.setActiveTab(it) }
            }

            NavigationBar(
                containerColor = crt.surface,
                contentColor = crt.text,
                tonalElevation = 0.dp
            ) {
                tabs.forEach { tab ->
                    val selected = currentRoute == tab.route
                    NavigationBarItem(
                        selected = selected,
                        onClick = {
                            if (currentRoute != tab.route) {
                                navController.navigate(tab.route) {
                                    popUpTo(NavTab.Dashboard.route) { saveState = true }
                                    launchSingleTop = true
                                    restoreState = true
                                }
                            }
                        },
                        icon = {
                            Icon(
                                imageVector = tab.icon,
                                contentDescription = tab.title,
                                tint = if (selected) crt.accent else crt.muted
                            )
                        },
                        label = {
                            Text(
                                text = tab.title,
                                fontSize = 11.sp,
                                fontFamily = FontFamily.Monospace,
                                fontWeight = if (selected) FontWeight.Bold else FontWeight.Normal,
                                color = if (selected) crt.accent else crt.muted
                            )
                        },
                        colors = NavigationBarItemDefaults.colors(
                            indicatorColor = crt.accent.copy(alpha = 0.18f)
                        )
                    )
                }
            }
        },
        containerColor = crt.bg
    ) { innerPadding ->
        NavHost(
            navController = navController,
            startDestination = NavTab.Dashboard.route,
            modifier = Modifier.padding(innerPadding)
        ) {
            composable(NavTab.Dashboard.route) {
                DashboardScreen(
                    viewModel = viewModel,
                    onAddCommand = {
                        editingCommand = null
                        showCommandEditorSheet = true
                    },
                    onEditCommand = { cmd ->
                        editingCommand = cmd
                        showCommandEditorSheet = true
                    }
                )
            }

            composable(NavTab.Wled.route) {
                WledScreen(viewModel = viewModel)
            }

            composable(NavTab.Nodes.route) {
                EspNowNodesScreen(viewModel = viewModel)
            }

            composable(NavTab.Audio.route) {
                AudioSettingsScreen(viewModel = viewModel)
            }

            composable(NavTab.Wifi.route) {
                WifiPinoutScreen(viewModel = viewModel)
            }

            composable(NavTab.Events.route) {
                LiveEventsScreen(viewModel = viewModel)
            }
        }
    }

    // Connection Sheet Modal
    if (showConnectionSheet) {
        ConnectionSettingsSheet(
            mode = connectionMode,
            baseUrl = baseUrl,
            savedLanIps = savedLanIps,
            crtTheme = crtTheme,
            onModeChange = { viewModel.setConnectionMode(it) },
            onBaseUrlChange = { viewModel.setDeviceBaseUrl(it) },
            onThemeChange = { viewModel.setCrtTheme(it) },
            onDismiss = { showConnectionSheet = false }
        )
    }

    // Command Editor Bottom Sheet
    if (showCommandEditorSheet) {
        val editedCfg by viewModel.editedConfig.collectAsState()
        CommandEditorBottomSheet(
            command = editingCommand,
            availableNodes = editedCfg?.nodes ?: emptyList(),
            onDismiss = { showCommandEditorSheet = false },
            onSave = { cmd ->
                viewModel.addOrUpdateCommand(cmd)
            },
            onTest = { action ->
                viewModel.testAction(action)
            }
        )
    }

    // Reboot Required Prompt Dialog
    if (showRebootDialog) {
        AlertDialog(
            onDismissRequest = { viewModel.dismissRebootDialog() },
            containerColor = crt.surface,
            title = {
                Text(
                    text = "REBOOT REQUIRED",
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.warning
                )
            },
            text = {
                Text(
                    text = "Wi-Fi network or microphone pin configuration changes require a device reboot to take effect.",
                    color = crt.textSoft
                )
            },
            confirmButton = {
                TextButton(onClick = { viewModel.rebootDevice() }) {
                    Text("REBOOT NOW", fontFamily = FontFamily.Monospace, color = crt.accent)
                }
            },
            dismissButton = {
                TextButton(onClick = { viewModel.dismissRebootDialog() }) {
                    Text("LATER", fontFamily = FontFamily.Monospace, color = crt.muted)
                }
            }
        )
    }
}
