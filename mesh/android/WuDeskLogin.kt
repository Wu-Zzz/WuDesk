package com.tailscale.ipn.ui.view

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Intent
import android.net.Uri
import android.os.PersistableBundle
import android.widget.Toast
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.*
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import com.tailscale.ipn.ui.notifier.Notifier
import com.tailscale.ipn.ui.util.set
import com.tailscale.ipn.ui.viewModel.MainViewModel
import kotlinx.coroutines.delay

// Keep the request across temporary backend transitions out of ConnectView.
// LocalAPI success means that login started, not that a browser URL is ready.
internal class WuDeskLogin {
  var pending by mutableStateOf(false)
  var failed by mutableStateOf(false)
  var attempt by mutableIntStateOf(0)

  fun start(model: MainViewModel) {
    if (pending) return
    val token = ++attempt
    failed = false
    pending = true
    Notifier.browseToURL.set(null)
    model.login { result ->
      if (result.isFailure && token == attempt && pending) {
        pending = false
        failed = true
      }
    }
  }
}

@Composable
internal fun rememberWuDeskLogin(): WuDeskLogin {
  val login = remember { WuDeskLogin() }
  val url by Notifier.browseToURL.collectAsState()
  LaunchedEffect(login.attempt, url) {
    if (!url.isNullOrBlank()) {
      login.pending = false
      login.failed = false
    } else if (login.pending) {
      delay(25000)
      if (login.pending && Notifier.browseToURL.value.isNullOrBlank()) {
        login.pending = false
        login.failed = true
      }
    }
  }
  return login
}

@Composable
internal fun WuDeskLoginHelp(login: WuDeskLogin) {
  val context = LocalContext.current
  val zh = LocalConfiguration.current.locales[0].language == "zh"
  val url by Notifier.browseToURL.collectAsState()
  val link = url?.takeIf { it.startsWith("https://") && !Uri.parse(it).host.isNullOrBlank() }
  if (login.pending) {
    Text(if (zh) "正在获取登录链接…" else "Requesting sign-in link…")
  } else if (link != null) {
    TextButton(onClick = {
      val browse = Intent(Intent.ACTION_VIEW, Uri.parse(link)).addCategory(Intent.CATEGORY_BROWSABLE)
      try {
        context.startActivity(Intent.createChooser(browse, null))
      } catch (_: android.content.ActivityNotFoundException) {
        Toast.makeText(context, if (zh) "没有可用的浏览器" else "No browser available", Toast.LENGTH_LONG).show()
      }
    }) { Text(if (zh) "选择浏览器打开" else "Open in browser") }
    TextButton(onClick = {
      val clip = ClipData.newPlainText("Tailscale", link)
      clip.description.extras = PersistableBundle().apply { putBoolean("android.content.extra.IS_SENSITIVE", true) }
      val clipboard = context.getSystemService(android.content.Context.CLIPBOARD_SERVICE) as ClipboardManager
      clipboard.setPrimaryClip(clip)
      Toast.makeText(context, if (zh) "登录链接已复制，请勿分享" else "Sign-in link copied. Keep it private.", Toast.LENGTH_SHORT).show()
    }) { Text(if (zh) "复制登录链接" else "Copy sign-in link") }
  } else if (login.failed) {
    Text(if (zh) "未取得登录链接，请检查网络后重新登录。" else "No sign-in link received. Check your network and try again.")
  }
}
