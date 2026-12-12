package com.tailscale.ipn.ui.view

import android.content.Intent
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.ui.platform.LocalContext
import androidx.compose.runtime.*
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.repeatOnLifecycle
import com.tailscale.ipn.R
import com.tailscale.ipn.ui.localapi.Client
import com.tailscale.ipn.ui.model.Ipn
import com.tailscale.ipn.ui.model.IpnState
import com.tailscale.ipn.ui.model.Netmap
import com.tailscale.ipn.ui.model.Tailcfg
import com.tailscale.ipn.ui.notifier.Notifier
import com.tailscale.ipn.ui.theme.off
import com.tailscale.ipn.ui.theme.on
import java.time.Instant
import java.time.OffsetDateTime
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.withTimeoutOrNull

private enum class Presence { ONLINE, RECENT, OFFLINE, UNKNOWN }
private val LocalPeers = compositionLocalOf<Map<String, Presence>> { emptyMap() }

// One local snapshot for the visible VPN screen. Do not probe every peer,
// or interpret outgoing traffic alone as proof that the other end answered.
@Composable
internal fun WuDeskPresence(content: @Composable () -> Unit) {
  val lifecycle = LocalLifecycleOwner.current.lifecycle
  val state by Notifier.state.collectAsState()
  val map by Notifier.netmap.collectAsState()
  val self = map?.SelfNode?.Key
  val peers by produceState<Map<String, Presence>>(emptyMap(), lifecycle, self, state) {
    value = emptyMap()
    if (state != Ipn.State.Running || self.isNullOrEmpty()) return@produceState
    lifecycle.repeatOnLifecycle(Lifecycle.State.STARTED) {
      try {
        while (isActive) {
          val snapshot = withTimeoutOrNull(5000) {
            val response = CompletableDeferred<IpnState.Status?>()
            Client(this).status { response.complete(it.getOrNull()) }
            response.await()
          }
          val now = Instant.now().epochSecond
          value = if (snapshot != null && snapshot.Self?.PublicKey == self && snapshot.BackendState == "Running") {
            val stale = snapshot.Health.orEmpty().any {
              it.contains("coordination server", ignoreCase = true) ||
                  it.contains("control server", ignoreCase = true) ||
                  it.contains("fetch control key", ignoreCase = true)
            }
            snapshot.Peer.orEmpty().mapValues { (_, peer) ->
              val timestamp = peer.LastHandshake?.let { runCatching { OffsetDateTime.parse(it).toEpochSecond() }.getOrNull() }
              when {
                !stale && peer.Online -> Presence.ONLINE
                timestamp != null && now - timestamp in 0L..179L -> Presence.RECENT
                stale -> Presence.UNKNOWN
                else -> Presence.OFFLINE
              }
            }
          } else emptyMap()
          delay(5000)
        }
      } finally {
        value = emptyMap()
      }
    }
  }
  CompositionLocalProvider(LocalPeers provides peers, content = content)
}

@Composable
private fun presence(node: Tailcfg.Node, map: Netmap.NetworkMap?): Presence {
  val state by Notifier.state.collectAsState()
  if (state != Ipn.State.Running) return Presence.UNKNOWN
  if (node.StableID != null && node.StableID == map?.SelfNode?.StableID) return Presence.ONLINE
  return LocalPeers.current[node.Key] ?: when (node.Online) {
    true -> Presence.ONLINE
    false -> Presence.OFFLINE
    null -> Presence.UNKNOWN
  }
}

@Composable
internal fun peerColor(node: Tailcfg.Node, map: Netmap.NetworkMap?) =
    when (presence(node, map)) {
      Presence.ONLINE, Presence.RECENT -> MaterialTheme.colorScheme.on
      Presence.OFFLINE -> MaterialTheme.colorScheme.off
      Presence.UNKNOWN -> MaterialTheme.colorScheme.outline
    }

@Composable
internal fun peerStatus(node: Tailcfg.Node, map: Netmap.NetworkMap?): String {
  val zh = LocalConfiguration.current.locales[0].language == "zh"
  return when (presence(node, map)) {
    Presence.ONLINE -> stringResource(R.string.connected)
    Presence.RECENT -> if (zh) "刚刚连通" else "Recently reachable"
    Presence.OFFLINE -> stringResource(R.string.not_connected)
    Presence.UNKNOWN -> if (zh) "状态未知" else "Status unknown"
  }
}

@Composable
internal fun WuDeskConnect(node: Tailcfg.Node) {
  val ip = node.primaryIPv4Address ?: return
  val context = LocalContext.current
  val zh = LocalConfiguration.current.locales[0].language == "zh"
  TextButton(onClick = {
    val intent = Intent(context, cn.crossdesk.mobile.MainActivity::class.java)
        .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP)
        .putExtra("mesh_peer", ip)
    context.startActivity(intent)
  }) {
    Text(if (zh) "连接" else "Connect")
  }
}
