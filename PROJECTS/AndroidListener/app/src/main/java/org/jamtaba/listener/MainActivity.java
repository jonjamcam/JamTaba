package org.jamtaba.listener;
import android.app.Activity;
import android.os.Bundle;
import android.widget.*;
import android.view.View;
import android.graphics.Color;
import org.json.*;
public final class MainActivity extends Activity {
 private LinearLayout list;
 private EditText host;
 private TextView status;
 private JSONArray rooms;
 @Override public void onCreate(Bundle state) {
  super.onCreate(state);
  LinearLayout root=new LinearLayout(this); root.setOrientation(1);
  int pad=(int)(16*getResources().getDisplayMetrics().density);
  root.setPadding(pad,pad,pad,pad);
  root.setOnApplyWindowInsetsListener((v,i)->{android.graphics.Insets x=null; if(android.os.Build.VERSION.SDK_INT>=30){x=i.getInsets(android.view.WindowInsets.Type.systemBars());v.setPadding(pad+x.left,pad+x.top,pad+x.right,pad+x.bottom);}else{v.setPadding(pad+i.getSystemWindowInsetLeft(),pad+i.getSystemWindowInsetTop(),pad+i.getSystemWindowInsetRight(),pad+i.getSystemWindowInsetBottom());}return i;});
  TextView title=new TextView(this);title.setText("JamTaba Listener");title.setTextSize(26);root.addView(title);
  status=new TextView(this);status.setText("Development preview — playback not implemented");root.addView(status);
  host=new EditText(this);host.setSingleLine(true);host.setHint("NINJAM host:port");root.addView(host);
  Button add=new Button(this);add.setText("Save room");root.addView(add);
  ScrollView scroll=new ScrollView(this);list=new LinearLayout(this);list.setOrientation(1);scroll.addView(list);root.addView(scroll,new LinearLayout.LayoutParams(-1,0,1));
  try{rooms=new JSONArray(getPreferences(0).getString("rooms","[]"));}catch(JSONException e){rooms=new JSONArray();}
  add.setOnClickListener(v->save());render();setContentView(root);
 }
 private void save(){
  String s=host.getText().toString().trim().toLowerCase(java.util.Locale.ROOT);
  if(!s.matches("[a-z0-9][a-z0-9.-]*:[0-9]{1,5}")||s.substring(0,s.lastIndexOf(':')).endsWith(".onion")){host.setError("Enter a public hostname and port");return;}
  int port=Integer.parseInt(s.substring(s.lastIndexOf(':')+1));if(port<1||port>65535){host.setError("Invalid port");return;}
  for(int i=0;i<rooms.length();i++)if(s.equals(rooms.optString(i)))return;
  rooms.put(s);persist();host.setText("");render();
 }
 private void persist(){getPreferences(0).edit().putString("rooms",rooms.toString()).apply();}
 private void render(){list.removeAllViews();for(int i=0;i<rooms.length();i++){final int index=i;LinearLayout row=new LinearLayout(this);TextView name=new TextView(this);name.setText(rooms.optString(i));row.addView(name,new LinearLayout.LayoutParams(0,-2,1));Button remove=new Button(this);remove.setText("Remove");remove.setOnClickListener(v->{rooms.remove(index);persist();render();});row.addView(remove);list.addView(row);}}
}
