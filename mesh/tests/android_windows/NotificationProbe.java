package test.wudesk.notification;
import android.app.*;import android.content.*;import android.net.*;import android.os.*;
import org.json.*;import java.net.*;import java.io.*;import java.lang.reflect.*;
public class NotificationProbe extends Instrumentation {
 Bundle args;ClassLoader loader;Object backend;
 public void onCreate(Bundle x){args=x;super.onCreate(x);start();}
 String api(String verb,String path,JSONObject j)throws Exception{
 Class<?> in=loader.loadClass("libtailscale.InputStream"); Method m=loader.loadClass("libtailscale.Application").getMethod("callLocalAPI",long.class,String.class,String.class,in);
 Object b=j==null?null:loader.loadClass("com.tailscale.ipn.ui.util.InputStreamAdapter").getConstructor(InputStream.class).newInstance(new ByteArrayInputStream(j.toString().getBytes("UTF-8")));
 Object r=m.invoke(backend,25000L,verb,"/localapi/v0/"+path,b);Class<?> c=m.getReturnType(); Number status=(Number)c.getMethod("statusCode").invoke(r); if(status.intValue()>=400)throw new IOException(path+" http "+status);
 byte[] data=(byte[])c.getMethod("bodyBytes").invoke(r);return data==null?"":new String(data,"UTF-8");}
 void mark(String s){android.util.Log.i("WuDeskTest",s);}
 public void onStart(){mark("INSTRUMENTATION");Bundle out=new Bundle();String stage="startup";try{Context ctx=getTargetContext();ctx.getSharedPreferences("settings",0).edit().putBoolean("networkConsent",true).commit();loader=ctx.getClassLoader();ctx.getSharedPreferences("introScreen",0).edit().putBoolean("seen",true).commit();
 mark("START_HOME"); Activity a=startActivitySync(new Intent().setClassName(ctx,"cn.crossdesk.mobile.MainActivity").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));Thread.sleep(1000);mark("HOME_STARTED");Object app=ctx.getApplicationContext();Class<?> ac=loader.loadClass("com.tailscale.ipn.App");backend=ac.getMethod("getLibtailscaleApp").invoke(app);
 ac.getMethod("startForegroundForLogin").invoke(app);stage="prefs";mark("START_PREFS");JSONObject p=new JSONObject(api("PATCH","prefs",new JSONObject().put("ControlURLSet",true).put("ControlURL","http://127.0.0.1:17981").put("LoggedOutSet",true).put("LoggedOut",false)));p.put("WantRunning",true);stage="start";mark("START_NETWORK");
 api("POST","start",new JSONObject().put("UpdatePrefs",p).put("AuthKey","unused-test-value"));api("POST","login-interactive",null);ac.getMethod("startVPN").invoke(app);
 String state="";ConnectivityManager cm=(ConnectivityManager)ctx.getSystemService(Context.CONNECTIVITY_SERVICE);boolean vpn=false; for(int i=0;i<120;i++){JSONObject st=new JSONObject(api("GET","status",null));state=st.optString("BackendState");NetworkCapabilities cap=cm.getNetworkCapabilities(cm.getActiveNetwork());vpn=cap!=null&&cap.hasTransport(NetworkCapabilities.TRANSPORT_VPN);if(vpn&&state.equals("Running"))break;Thread.sleep(500);}
 out.putString("backend",state);out.putString("vpn",String.valueOf(vpn));String here=new JSONObject(api("GET","status",null)).getJSONArray("TailscaleIPs").getString(0);
 if(!vpn||!"Running".equals(state)) throw new IllegalStateException();
 android.util.Log.i("WuDeskTest", "VPN_READY "+here);
 stage="remote home";
ctx.getSharedPreferences("settings",0).edit().putBoolean("networkConsent",true).commit();
mark("HOME_ACTIVE");Thread.sleep(2500);stage="direct connect";mark("START_DIAL");
String peer=args.getString("peer")+":52888";
Method prompt=a.getClass().getDeclaredMethod("promptConnection",String.class);prompt.setAccessible(true);
runOnMainSync(()->{try{prompt.invoke(a,peer);}catch(Exception err){throw new RuntimeException(err);}});
Thread.sleep(2600);
Field pd=a.getClass().getDeclaredField("passwordDialog");pd.setAccessible(true);Dialog dialog=(Dialog)pd.get(a);
if(dialog==null)throw new Error("no password dialog");
runOnMainSync(()->{android.view.View v=dialog.getWindow().getDecorView();setText(v);clickConnect(v);});
mark("CONNECT_SENT");Thread.sleep(4500);stage="read error";
 Field ready=a.getClass().getDeclaredField("ready");ready.setAccessible(true);
 Field sw=a.getClass().getDeclaredField("videoWidth");sw.setAccessible(true);
 Field ses=a.getClass().getDeclaredField("session");ses.setAccessible(true);
 for(int i=0;i<47 && !ready.getBoolean(a) && ses.get(a)!=null;i++)Thread.sleep(900);
 if(ready.getBoolean(a)){
    for(int i=0;i<50 && sw.getInt(a)==0;i++)Thread.sleep(500);
    out.putInt("decodedWidth",sw.getInt(a));
    out.putBoolean("connected",true);
    android.util.Log.i("WuDeskTest","READY "+sw.getInt(a));
    for(int i=0;i<250;i++){
      if(new File("/sdcard/Android/data/"+ctx.getPackageName()+"/files/test-stop").exists())break;
      Thread.sleep(1000);
    }
 } else {
    Field cd=a.getClass().getDeclaredField("connectionDialog");cd.setAccessible(true);AlertDialog alert=(AlertDialog)cd.get(a);
    if(alert!=null){android.widget.TextView msg=alert.findViewById(android.R.id.message);
    if(msg!=null){java.util.regex.Matcher why=java.util.regex.Pattern.compile("WD-IP-[A-Z_]+").matcher(msg.getText());if(why.find())android.util.Log.i("WuDeskTest",why.group());}}
    android.util.Log.i("WuDeskTest","SESSION FAILED");
    out.putString("stage",stage);
 }
 }catch(Throwable e){out.putString("error",stage+" "+e.getClass().getSimpleName());android.util.Log.e("WuDeskTest","FAILED "+stage+" "+e.getClass().getSimpleName());}
 finish(-1,out);}
void setText(android.view.View v){if(v instanceof android.widget.EditText)((android.widget.EditText)v).setText(args.getString("testCode"));if(v instanceof android.view.ViewGroup){android.view.ViewGroup g=(android.view.ViewGroup)v;for(int i=0;i<g.getChildCount();i++)setText(g.getChildAt(i));}}
boolean clickConnect(android.view.View v){if(v instanceof android.widget.TextView&&v.isClickable()&&("连接".equals(((android.widget.TextView)v).getText().toString())||"Connect".equals(((android.widget.TextView)v).getText().toString())))return v.performClick();if(v instanceof android.view.ViewGroup){android.view.ViewGroup g=(android.view.ViewGroup)v;for(int i=0;i<g.getChildCount();i++)if(clickConnect(g.getChildAt(i)))return true;}return false;}
}
