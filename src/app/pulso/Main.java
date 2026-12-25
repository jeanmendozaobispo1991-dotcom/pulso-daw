package app.pulso;

import android.Manifest;
import android.app.Activity;
import android.content.*;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Bundle;
import android.util.Base64;
import android.view.WindowManager;
import android.webkit.*;
import java.io.*;

/** Contenedor Android de Pulso: carga assets/index.html y da micrófono, importación y guardado. */
public class Main extends Activity {
  static final String HOST = "pulso.local";
  WebView web;
  PermissionRequest pending;
  ValueCallback<Uri[]> picker;
  Uri out;
  OutputStream os;

  @Override protected void onCreate(Bundle b) {
    super.onCreate(b);
    getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    getWindow().setStatusBarColor(0xff262527);
    getWindow().setNavigationBarColor(0xff262527);
    web = new WebView(this);
    web.setBackgroundColor(0xff1b1a1c);
    WebSettings s = web.getSettings();
    s.setJavaScriptEnabled(true);
    s.setDomStorageEnabled(true);
    s.setMediaPlaybackRequiresUserGesture(false);
    s.setAllowFileAccess(false);
    s.setTextZoom(100);
    web.addJavascriptInterface(new Bridge(), "Android");
    web.setWebViewClient(new WebViewClient() {
      @Override public WebResourceResponse shouldInterceptRequest(WebView v, WebResourceRequest r) {
        if ("blob".equals(r.getUrl().getScheme()) || "data".equals(r.getUrl().getScheme())) return null;
        try {
          if (HOST.equals(r.getUrl().getHost()) && "/index.html".equals(r.getUrl().getPath()))
            return new WebResourceResponse("text/html", "utf-8", getAssets().open("index.html"));
        } catch (IOException e) { /* respuesta vacía */ }
        return new WebResourceResponse("text/plain", "utf-8", new ByteArrayInputStream(new byte[0]));
      }
      @Override public boolean shouldOverrideUrlLoading(WebView v, String url) { return true; }
    });
    web.setWebChromeClient(new WebChromeClient() {
      @Override public void onPermissionRequest(PermissionRequest r) {
        if (!HOST.equals(r.getOrigin().getHost())) { r.deny(); return; }
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED)
          r.grant(new String[]{PermissionRequest.RESOURCE_AUDIO_CAPTURE});
        else { pending = r; requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, 1); }
      }
      @Override public boolean onShowFileChooser(WebView v, ValueCallback<Uri[]> cb, FileChooserParams p) {
        if (picker != null) picker.onReceiveValue(null);
        picker = cb;
        Intent i = new Intent(Intent.ACTION_GET_CONTENT).addCategory(Intent.CATEGORY_OPENABLE).setType("audio/*");
        try { startActivityForResult(i, 2); }
        catch (ActivityNotFoundException e) { picker = null; return false; }
        return true;
      }
    });
    setContentView(web);
    web.loadUrl("https://" + HOST + "/index.html");
  }

  @Override public void onRequestPermissionsResult(int c, String[] p, int[] g) {
    if (pending == null) return;
    if (g.length > 0 && g[0] == PackageManager.PERMISSION_GRANTED)
      pending.grant(new String[]{PermissionRequest.RESOURCE_AUDIO_CAPTURE});
    else pending.deny();
    pending = null;
  }

  @Override protected void onActivityResult(int c, int res, Intent d) {
    if (c != 2 || picker == null) return;
    picker.onReceiveValue(res == RESULT_OK && d != null && d.getData() != null ? new Uri[]{d.getData()} : null);
    picker = null;
  }

  @Override public void onBackPressed() {
    web.evaluateJavascript("window.goBack?goBack():false", new ValueCallback<String>() {
      @Override public void onReceiveValue(String v) { if (!"true".equals(v)) moveTaskToBack(true); }
    });
  }

  @Override protected void onStop() {
    super.onStop();
    web.evaluateJavascript("window.appPause&&appPause()", null);
  }

  @Override protected void onDestroy() { web.destroy(); super.onDestroy(); }

  class Bridge {
    @JavascriptInterface public boolean begin(String name) {
      try {
        ContentValues v = new ContentValues();
        v.put("_display_name", name);
        v.put("mime_type", "audio/x-wav");
        v.put("relative_path", "Download/Pulso");
        v.put("is_pending", 1);
        out = getContentResolver().insert(Uri.parse("content://media/external/downloads"), v);
        os = new BufferedOutputStream(getContentResolver().openOutputStream(out));
        return true;
      } catch (Exception e) { return false; }
    }
    @JavascriptInterface public boolean chunk(String b64) {
      try { os.write(Base64.decode(b64, Base64.DEFAULT)); return true; }
      catch (Exception e) {
        try { os.close(); } catch (Exception x) { }
        getContentResolver().delete(out, null, null);
        return false;
      }
    }
    @JavascriptInterface public boolean end() {
      try {
        os.close();
        ContentValues v = new ContentValues();
        v.put("is_pending", 0);
        getContentResolver().update(out, v, null, null);
        return true;
      } catch (Exception e) { return false; }
    }
    @JavascriptInterface public void share() {
      if (out == null) return;
      Intent i = new Intent(Intent.ACTION_SEND).setType("audio/x-wav").putExtra(Intent.EXTRA_STREAM, out)
          .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
      i.setClipData(ClipData.newRawUri("", out));
      startActivity(Intent.createChooser(i, "Compartir"));
    }
  }
}
