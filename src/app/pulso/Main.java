package app.pulso;

import android.Manifest;
import android.app.Activity;
import android.content.*;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.media.*;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.util.Base64;
import android.view.WindowManager;
import android.webkit.*;
import java.io.*;
import java.nio.ByteBuffer;
import java.util.List;
import org.json.*;

/** Contenedor Android de Pulso: carga assets/index.html y da micrófono, importación y guardado. */
public class Main extends Activity {
  static final String HOST = "pulso.local";
  WebView web;
  PermissionRequest pending;
  ValueCallback<Uri[]> picker;
  Uri out;
  OutputStream os;
  String mime = "audio/x-wav";
  volatile Uri inn; // proyecto que llegó desde otra app
  MediaPlayer player;
  static final Uri AUDIO = Uri.parse("content://media/external/audio/media");
  static final String READ = Build.VERSION.SDK_INT >= 33 ? "android.permission.READ_MEDIA_AUDIO" : "android.permission.READ_EXTERNAL_STORAGE";

  Uri from(Intent i) {
    if (i == null || (i.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0) return null;
    Uri u = Intent.ACTION_VIEW.equals(i.getAction()) ? i.getData() : Intent.ACTION_SEND.equals(i.getAction()) ? (Uri) i.getParcelableExtra(Intent.EXTRA_STREAM) : null;
    return u != null && "content".equals(u.getScheme()) ? u : null;
  }

  @Override protected void onNewIntent(Intent i) {
    super.onNewIntent(i);
    Uri u = from(i);
    if (u != null) { inn = u; web.evaluateJavascript("window.prjGet&&prjGet()", null); }
  }

  @Override protected void onCreate(Bundle b) {
    super.onCreate(b);
    if (b == null) inn = from(getIntent());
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
          List<String> q = r.getUrl().getPathSegments();
          if (HOST.equals(r.getUrl().getHost()) && q.size() > 0) {
            if (q.get(0).equals("piano.bin"))
              return new WebResourceResponse("application/octet-stream", null, getAssets().open("piano.bin"));
            if (q.get(0).equals("ejemplos.js"))
              return new WebResourceResponse("text/javascript", "utf-8", getAssets().open("ejemplos.js"));
            if (q.get(0).equals("mp3.js"))
              return new WebResourceResponse("text/javascript", "utf-8", getAssets().open("mp3.js"));
            if (q.get(0).equals("entrada")) {
              Uri u = inn; inn = null;
              if (u != null) return new WebResourceResponse("application/octet-stream", null, getContentResolver().openInputStream(u));
            }
            if (q.get(0).equals("audios.json"))
              return new WebResourceResponse("application/json", "utf-8", new ByteArrayInputStream(audios().getBytes("UTF-8")));
            if (q.get(0).equals("audio") && q.size() == 2)
              return new WebResourceResponse("application/octet-stream", null, getContentResolver().openInputStream(uri(q.get(1))));
            if (q.get(0).equals("pcm") && q.size() == 2)
              return new WebResourceResponse("application/octet-stream", null, new ByteArrayInputStream(decode(uri(q.get(1)))));
          }
        } catch (Exception e) { /* respuesta vacía: la app avisa que no se pudo leer */ }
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
        Intent i = new Intent(Intent.ACTION_GET_CONTENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
        String[] ac = p.getAcceptTypes(); // sin filtro: archivo de proyecto
        if (ac != null && ac.length > 0 && ac[0].startsWith("audio"))
          i.putExtra(Intent.EXTRA_MIME_TYPES, new String[]{"audio/*", "application/ogg", "application/x-flac"});
        else // directo en Descargas, no en Recientes
          i.setAction(Intent.ACTION_OPEN_DOCUMENT).putExtra("android.provider.extra.INITIAL_URI",
              Uri.parse("content://com.android.externalstorage.documents/document/primary%3ADownload"));
        try { startActivityForResult(i, 2); }
        catch (ActivityNotFoundException e) { picker = null; return false; }
        return true;
      }
    });
    setContentView(web);
    web.loadUrl("https://" + HOST + "/index.html");
  }

  @Override public void onRequestPermissionsResult(int c, String[] p, int[] g) {
    if (c == 3) {
      boolean ok = g.length > 0 && g[0] == PackageManager.PERMISSION_GRANTED;
      web.evaluateJavascript("audioPerm(" + ok + "," + (!ok && !shouldShowRequestPermissionRationale(READ)) + ")", null);
      return;
    }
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
    stopPreview();
    web.evaluateJavascript("window.appPause&&appPause()", null);
  }

  @Override protected void onDestroy() { web.destroy(); super.onDestroy(); }

  static Uri uri(String id) { return ContentUris.withAppendedId(AUDIO, Long.parseLong(id)); }

  /** Lista de audios del celular, los más nuevos primero. */
  String audios() throws JSONException {
    if (checkSelfPermission(READ) != PackageManager.PERMISSION_GRANTED) return "{\"perm\":false}";
    JSONArray a = new JSONArray();
    Cursor c = getContentResolver().query(AUDIO,
        new String[]{"_id", "_display_name", "duration", "relative_path", "artist", "_size"}, null, null, "date_added DESC");
    if (c != null) try {
      while (c.moveToNext()) {
        String artist = c.getString(4);
        a.put(new JSONArray().put(c.getLong(0)).put(c.getString(1) == null ? "Audio" : c.getString(1)).put(c.getLong(2))
            .put(c.getString(3) == null ? "" : c.getString(3)).put(artist == null || artist.startsWith("<") ? "" : artist).put(c.getLong(5)));
      }
    } finally { c.close(); }
    return new JSONObject().put("perm", true).put("list", a).toString();
  }

  /** Decodifica con Android los formatos que el navegador interno no lee. Salida: frecuencia, canales y PCM de 16 bits. */
  byte[] decode(Uri u) throws IOException {
    MediaExtractor x = new MediaExtractor();
    MediaCodec m = null;
    ByteArrayOutputStream pcm = new ByteArrayOutputStream();
    try {
      x.setDataSource(this, u, null);
      MediaFormat f = null;
      for (int i = 0; i < x.getTrackCount() && f == null; i++)
        if (x.getTrackFormat(i).getString(MediaFormat.KEY_MIME).startsWith("audio/")) { f = x.getTrackFormat(i); x.selectTrack(i); }
      if (f == null) throw new IOException("sin audio");
      int rate = f.getInteger(MediaFormat.KEY_SAMPLE_RATE), ch = f.getInteger(MediaFormat.KEY_CHANNEL_COUNT);
      m = MediaCodec.createDecoderByType(f.getString(MediaFormat.KEY_MIME));
      m.configure(f, null, null, 0);
      m.start();
      MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
      boolean fed = false, done = false;
      while (!done && pcm.size() < 120000000) {
        if (!fed) {
          int i = m.dequeueInputBuffer(10000);
          if (i >= 0) {
            int n = x.readSampleData(m.getInputBuffer(i), 0);
            if (n < 0) { m.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM); fed = true; }
            else { m.queueInputBuffer(i, 0, n, x.getSampleTime(), 0); x.advance(); }
          }
        }
        int o = m.dequeueOutputBuffer(info, 10000);
        if (o == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
          rate = m.getOutputFormat().getInteger(MediaFormat.KEY_SAMPLE_RATE);
          ch = m.getOutputFormat().getInteger(MediaFormat.KEY_CHANNEL_COUNT);
        } else if (o >= 0) {
          ByteBuffer b = m.getOutputBuffer(o);
          byte[] d = new byte[info.size];
          b.position(info.offset);
          b.get(d);
          pcm.write(d);
          m.releaseOutputBuffer(o, false);
          done = (info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0;
        }
      }
      ByteBuffer h = ByteBuffer.allocate(8);
      h.putInt(rate).putInt(ch);
      ByteArrayOutputStream all = new ByteArrayOutputStream(pcm.size() + 8);
      all.write(h.array());
      pcm.writeTo(all);
      return all.toByteArray();
    } finally {
      if (m != null) m.release();
      x.release();
    }
  }

  void stopPreview() {
    if (player != null) { player.release(); player = null; }
  }

  class Bridge {
    @JavascriptInterface public boolean hasIn() { return inn != null; }
    @JavascriptInterface public void askAudio() {
      runOnUiThread(new Runnable() { @Override public void run() { requestPermissions(new String[]{READ}, 3); } });
    }
    @JavascriptInterface public void appSettings() {
      startActivity(new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:" + getPackageName())));
    }
    /** Escucha previa. Con id vacío solo se detiene. */
    @JavascriptInterface public void preview(final String id) {
      runOnUiThread(new Runnable() { @Override public void run() {
        stopPreview();
        if (id == null || id.isEmpty()) return;
        try {
          player = new MediaPlayer();
          player.setDataSource(Main.this, uri(id));
          player.setOnPreparedListener(new MediaPlayer.OnPreparedListener() {
            @Override public void onPrepared(MediaPlayer p) { if (p == player) p.start(); }
          });
          player.setOnCompletionListener(new MediaPlayer.OnCompletionListener() {
            @Override public void onCompletion(MediaPlayer p) { if (p == player) web.evaluateJavascript("previewEnd()", null); }
          });
          player.prepareAsync();
        } catch (Exception e) {
          stopPreview();
          web.evaluateJavascript("previewEnd(true)", null);
        }
      } });
    }
    @JavascriptInterface public boolean begin(String name) { return beginAs(name, "audio/x-wav"); }
    @JavascriptInterface public boolean beginAs(String name, String type) {
      try {
        mime = type;
        ContentValues v = new ContentValues();
        v.put("_display_name", name);
        v.put("mime_type", type);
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
      Intent i = new Intent(Intent.ACTION_SEND).setType(mime).putExtra(Intent.EXTRA_STREAM, out)
          .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
      i.setClipData(ClipData.newRawUri("", out));
      startActivity(Intent.createChooser(i, "Compartir"));
    }
  }
}
