using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;

static class Program {
    [DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(IntPtr value);
    [STAThread] static void Main(string[] args) {
        try { SetProcessDpiAwarenessContext(new IntPtr(-4)); } catch (EntryPointNotFoundException) {}
        Application.EnableVisualStyles();
        if (args.Length == 2 && (args[0]=="--host" || args[0]=="--session" || args[0]=="--embedded" || args[0]=="--receive"))
            Application.Run(new Engine(uint.Parse(args[1]),args[0]));
        else Application.Run(new Bench());
    }
    public static string Encode(string s) { return Convert.ToBase64String(Encoding.UTF8.GetBytes(s)); }
}

// Only synthetic faders and empty native panels belong to the test host.
class Bench : Form {
    Process helper;
    readonly Panel[] slots = new Panel[4];
    readonly string[] peers = {"B","C","D","E"};
    readonly Button toggle = new Button {Text="Start video", Width=120,Height=32};
    readonly CheckBox pair = new CheckBox {Text="Second PC (B)",AutoSize=true};
    readonly NumericUpDown count = new NumericUpDown {Minimum=1,Maximum=4,Value=4,Width=48};
    public Bench() {
        Text="JamTaba • External video bench"; ClientSize=new Size(690,480); MinimumSize=new Size(520,340);
        var bar=new FlowLayoutPanel {Dock=DockStyle.Top,Height=48,Padding=new Padding(5)};
        bar.Controls.AddRange(new Control[]{toggle,pair,new Label{Text="Tracks",AutoSize=true},count});
        var grid=new TableLayoutPanel {Dock=DockStyle.Fill,ColumnCount=4,RowCount=1,BackColor=Color.FromArgb(18,31,48)};
        Controls.Add(grid); Controls.Add(bar);
        for(int i=0;i<4;i++) {
            grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,25));
            var strip=new Panel {Dock=DockStyle.Fill,BackColor=Color.FromArgb(40,58,82)};
            slots[i]=new Panel {Dock=DockStyle.Bottom,BackColor=Color.Black};
            var header=new Label {Dock=DockStyle.Top,TextAlign=ContentAlignment.MiddleCenter,ForeColor=Color.White,Text=peers[i]};
            strip.Controls.Add(new TrackBar {Orientation=Orientation.Vertical,Dock=DockStyle.Fill,Value=7});
            strip.Controls.Add(header); strip.Controls.Add(slots[i]); grid.Controls.Add(strip,i,0);
            var target=slots[i];
            strip.Resize+=(s,e)=>target.Height=Math.Min(165,strip.Width*3/4);
            if(i==0) pair.CheckedChanged+=(s,e)=>header.Text=peers[0]=pair.Checked?"A":"B";
        }
        count.ValueChanged+=(s,e)=>Send();
        toggle.Click+=(s,e)=>{
            if(helper!=null){Stop();return;}
            var start=new ProcessStartInfo(Application.ExecutablePath,"--host "+Process.GetCurrentProcess().Id)
                {UseShellExecute=false,RedirectStandardInput=true};
            helper=Process.Start(start); pair.Enabled=false; toggle.Text="Stop video"; Send();
        };
        var watch=new Timer{Interval=400}; watch.Tick+=(s,e)=>{if(helper!=null && helper.HasExited)Stop();}; watch.Start();
        FormClosed+=(s,e)=>Stop();
    }
    void Send() {
        if(helper==null)return;
        try {
            helper.StandardInput.WriteLine(Program.Encode(pair.Checked?"B":"A")+" "+string.Join(" ",
                Enumerable.Range(0,(int)count.Value).Select(i=>slots[i].Handle.ToInt64()+":"+Program.Encode(peers[i]))));
        } catch(IOException){Stop();}
    }
    void Stop() {
        if(helper==null)return;
        try { if(!helper.HasExited) helper.StandardInput.WriteLine("STOP"); } catch(IOException) {}
        helper.Dispose(); helper=null; pair.Enabled=true; toggle.Text="Start video";
    }
}

class Engine : Form {
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint id);
    [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h,out Rectangle r);
    [DllImport("user32.dll",SetLastError=true)] static extern IntPtr SetParent(IntPtr child,IntPtr parent);
    readonly uint host;
    readonly Dictionary<IntPtr,Panel> panels=new Dictionary<IntPtr,Panel>();
    readonly TextBox code=new TextBox {Width=155,MaxLength=64,UseSystemPasswordChar=true};
    readonly Button live=new Button {Text="Share camera",Width=120,Enabled=false};
    readonly Label status=new Label {Dock=DockStyle.Bottom,Height=48,Text="Local test video • No camera or network required."};
    CoreWebView2Environment env;
    string last="", local="", secret="";
    WebView2 sender;
    readonly Stopwatch clock=Stopwatch.StartNew();
    Dictionary<int,double> cpu=new Dictionary<int,double>();
    double lastTime;
    void Measure(){
        double now=clock.Elapsed.TotalSeconds;
        if(now-lastTime<1)return;
        var next=new Dictionary<int,double>();
        double used=0, memory=0;
        try {
            var ids=env.GetProcessInfos().Select(info=>info.ProcessId).ToList();
            using(var me=Process.GetCurrentProcess())ids.Add(me.Id);
            foreach(int id in ids.Distinct()){
                try {
                    using(var proc=Process.GetProcessById(id)){
                        double seconds=proc.TotalProcessorTime.TotalSeconds, previous;
                        if(cpu.TryGetValue(id,out previous))used+=Math.Max(0,seconds-previous);
                        next[id]=seconds;
                        memory+=proc.PrivateMemorySize64/1048576.0;
                    }
                } catch(ArgumentException){} catch(InvalidOperationException){} catch(System.ComponentModel.Win32Exception){}
            }
            if(lastTime>0)Text=String.Format("Video + WebView2   |   {0} tiles   |   CPU {1:F1}%   |   {2:F0} MiB private",
                panels.Count,100*used/(now-lastTime)/Environment.ProcessorCount,memory);
            cpu=next;
        } catch(COMException){} catch(NotImplementedException){}
        lastTime=now;
    }
    readonly bool session, embedded, receiveOnly;
    public Engine(uint pid, string mode) {
        session=mode!="--host";
        receiveOnly=mode=="--receive";
        embedded=receiveOnly || mode=="--embedded";
        if(embedded) {
            // Keep a message pump for WebView2. Only the reparented panels are visible.
            ShowInTaskbar=false;
            FormBorderStyle=FormBorderStyle.None;
            StartPosition=FormStartPosition.Manual;
            Location=new Point(-32000,-32000);
            Opacity=0;
        }
        host=pid; Text="JamTaba Video • Close to stop"; ClientSize=new Size(485,110);
        var bar=new FlowLayoutPanel{Dock=DockStyle.Top,Height=46,Padding=new Padding(6)};
        bar.Controls.AddRange(new Control[]{new Label{Text="Shared test phrase",AutoSize=true},code,live});
        Controls.Add(bar); Controls.Add(status);
        if(session) {
            bar.Hide();
            ClientSize=new Size(360,320);
            status.Text="VDO.Ninja • Allow camera access to share. Close to stop.";
        }
        live.Click+=(s,e)=>{
            if(code.Text.Length<12){status.Text="Use the same random phrase of at least 12 characters on both PCs.";return;}
            if(MessageBox.Show(this,"Share camera through VDO.Ninja? Use a unique phrase, never a server password. Anyone with the phrase and nickname can view.","Live test",MessageBoxButtons.OKCancel)!=DialogResult.OK)return;
            secret=code.Text; code.Clear(); live.Enabled=code.Enabled=false;
            ClientSize=new Size(485,460);
            sender=new WebView2 {Dock=DockStyle.Fill}; Controls.Add(sender); sender.BringToFront();
            LoadView(sender,local,true); ResetViews(); Apply(last);
            status.Text="Live • Allow camera in the preview. Close this window to disconnect.";
        };
        var timer=new Timer{Interval=100};
        timer.Tick+=(s,e)=>{
            if(!embedded)Measure();
            foreach(var h in panels.Keys.ToArray()){
                Rectangle r;
                if(!Owned(h)||!GetClientRect(h,out r)){Remove(h);continue;}
                if(panels[h].Size!=r.Size)panels[h].Size=r.Size;
            }
        };
        Shown+=async(s,e)=>{
            try {

                var line=Task.Run(() => Console.ReadLine());
                var profile=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"JamTabaVideo","Profile");
                env=await CoreWebView2Environment.CreateAsync(null,profile);
                timer.Start();
                while(!IsDisposed){
                    string next=await line;
                    if(next==null||next=="STOP")break;
                    Apply(next);line=Task.Run(() => Console.ReadLine());
                }
            } catch(Exception ex){if(!IsDisposed)MessageBox.Show("Video helper: "+ex.Message);}
            if(!IsDisposed)Close();
        };
        FormClosing+=(s,e)=>{timer.Stop();ResetViews();if(sender!=null)sender.Dispose();};
    }
    bool Owned(IntPtr h){uint id;return GetWindowThreadProcessId(h,out id)!=0 && id==host;}
    void Remove(IntPtr h){panels[h].Dispose();panels.Remove(h);}
    void ResetViews(){foreach(var h in panels.Keys.ToArray())Remove(h);}
    string Decode(string s){
        if (!session) return Encoding.UTF8.GetString(Convert.FromBase64String(s));
        if (s.Length!=32 || s.Any(c=>!Uri.IsHexDigit(c)))throw new InvalidDataException("Invalid video stream ID");
        return s;
    }
    void Apply(string line){
        last=line;
        var parts=line.Split(new[]{' '},StringSplitOptions.RemoveEmptyEntries);
        string id=Decode(parts[0]);
        if(session && local!="" && local!=id)throw new InvalidDataException("Session changed");
        local=id;
        if(session && !embedded && sender==null){
            sender=new WebView2 {Dock=DockStyle.Fill};
            Controls.Add(sender);
            sender.BringToFront();
            LoadView(sender,local,true);
        }
        live.Enabled=!session && secret=="" && local.Length>0;
        var keep=new HashSet<IntPtr>();
        foreach(string part in parts.Skip(1).Take(embedded && !receiveOnly ? 13 : 12)){
            var fields=part.Split(':');var h=new IntPtr(long.Parse(fields[0]));
            if(!Owned(h))continue;
            var name=Decode(fields[1]);
            bool publish=embedded && !receiveOnly && name==local;
            if(session && !publish && name==local)continue;
            keep.Add(h);
            if(panels.ContainsKey(h)){
                if((string)panels[h].Tag==name)continue;
                Remove(h);
            }
            var panel=new Panel{Tag=name,BackColor=Color.Black};
            // A WinForms child needs a managed parent before native reparenting.
            panel.Visible=false;
            Controls.Add(panel);
            if(SetParent(panel.Handle,h)==IntPtr.Zero){
                panel.Dispose();
                if(embedded)throw new InvalidOperationException("Cannot attach video. Check host DPI awareness.");
                status.Text="Cannot attach video. Check host DPI awareness.";continue;
            }
            panel.Location=Point.Empty;panel.Visible=true;
            panels.Add(h,panel);
            var view=new WebView2{Dock=DockStyle.Fill};
            panel.Controls.Add(view);LoadView(view,name,publish);
        }
        foreach(var h in panels.Keys.Where(h=>!keep.Contains(h)).ToArray())Remove(h);
    }
    async void LoadView(WebView2 view,string name,bool publish){
        try {
            await view.EnsureCoreWebView2Async(env);
            if(view.IsDisposed)return;
            var core=view.CoreWebView2;
            core.IsMuted=true;
            core.NewWindowRequested+=(s,e)=>e.Handled=true;
            core.PermissionRequested+=(s,e)=>{
                e.SavesInProfile=false;
                if(!publish||e.PermissionKind!=CoreWebView2PermissionKind.Camera||!e.Uri.StartsWith("https://vdo.ninja/"))
                    e.State=CoreWebView2PermissionState.Deny;
                else if(embedded) {
                    // Show permission outside the small preview and outside the WebView callback.
                    var deferral=e.GetDeferral();
                    BeginInvoke(new Action(()=>{
                        using(deferral) {
                            bool granted=MessageBox.Show("Allow VDO.Ninja to use your camera for this session?",
                                "JamTaba Video",MessageBoxButtons.YesNo,MessageBoxIcon.Question,
                                MessageBoxDefaultButton.Button2)==DialogResult.Yes;
                            e.State=granted ? CoreWebView2PermissionState.Allow : CoreWebView2PermissionState.Deny;
                            if(!granted)BeginInvoke(new Action(Close));
                        }
                    }));
                }
            };
            core.NavigationStarting+=(s,e)=>{
                if(!e.Uri.StartsWith("https://vdo.ninja/")&&!e.Uri.StartsWith("https://test.invalid/"))e.Cancel=true;
            };
            if(!session && secret==""){
                core.SetVirtualHostNameToFolderMapping("test.invalid",Path.Combine(Application.StartupPath,"media"),CoreWebView2HostResourceAccessKind.DenyCors);
                core.Navigate("https://test.invalid/index.html");
            } else {
                string id;
                if(session) id=name;
                else using(var sha=SHA256.Create())
                    id=BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(secret+"\n"+name.Trim().ToLowerInvariant()))).Replace("-","").Substring(0,24);
                core.Navigate("https://vdo.ninja/?"+(publish?"push=":"view=")+id+"&noaudio&audiodevice=0&width=320&height=240&fps=15"+(publish?"&webcam&autostart"+(embedded?"&cleanoutput=1":""):"&cleanoutput=1"));
            }
        }catch(Exception ex){
            if(view.IsDisposed)return;
            if(embedded){MessageBox.Show("JamTaba Video: "+ex.Message);Close();}
            else status.Text=ex.Message;
        }
    }
}
