using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace CydConverter {
  static class Program {
    [STAThread] static void Main() {
      Application.EnableVisualStyles();
      Application.SetCompatibleTextRenderingDefault(false);
      Application.Run(new MainForm());
    }
  }

  sealed class Card : Panel {
    public Color Fill = Theme.Card;
    public int Radius = 16;
    public Card() { DoubleBuffered = true; SetStyle(ControlStyles.ResizeRedraw, true); }
    protected override void OnPaintBackground(PaintEventArgs e) {
      e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
      using (var b = new SolidBrush(Theme.Back)) e.Graphics.FillRectangle(b, ClientRectangle);
      using (var p = Theme.Round(new Rectangle(0,0,Width-1,Height-1),Radius))
      using (var b = new SolidBrush(Fill)) e.Graphics.FillPath(b,p);
    }
    protected override void OnPaint(PaintEventArgs e) {
      base.OnPaint(e);
      e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
      using (var p = Theme.Round(new Rectangle(0,0,Width-1,Height-1),Radius))
      using (var pen = new Pen(Theme.Line)) e.Graphics.DrawPath(pen,p);
    }
  }
  sealed class Meter : Control {
    int value;
    public int Value {get{return value;}set{this.value=Math.Max(0,Math.Min(100,value));Invalidate();}}
    public Meter(){SetStyle(ControlStyles.UserPaint|ControlStyles.AllPaintingInWmPaint|ControlStyles.OptimizedDoubleBuffer,true);}
    protected override void OnPaint(PaintEventArgs e){
      var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;
      using(var p=Theme.Round(new Rectangle(0,0,Width-1,Height-1),7))
      using(var b=new SolidBrush(Theme.Card))g.FillPath(b,p);
      int w=(Width-2)*value/100;
      if(w>2)using(var p=Theme.Round(new Rectangle(1,1,w,Height-2),7))
      using(var b=new LinearGradientBrush(new Rectangle(1,1,w,Height-2),Theme.Accent,Theme.Teal,0f))g.FillPath(b,p);
    }
  }
  static class Theme {
    public static readonly Color Back=Color.FromArgb(17,21,34), Card=Color.FromArgb(28,35,53),
      Line=Color.FromArgb(56,68,93), Text=Color.FromArgb(235,241,255),
      Muted=Color.FromArgb(162,177,204), Accent=Color.FromArgb(140,173,255),
      Teal=Color.FromArgb(84,215,201);
    public static GraphicsPath Round(Rectangle r,int n) {
      int d=Math.Max(2,Math.Min(n*2,Math.Min(r.Width,r.Height)));
      var p=new GraphicsPath();
      p.AddArc(r.X,r.Y,d,d,180,90);p.AddArc(r.Right-d,r.Y,d,d,270,90);
      p.AddArc(r.Right-d,r.Bottom-d,d,d,0,90);p.AddArc(r.X,r.Bottom-d,d,d,90,90);
      p.CloseFigure();return p;
    }
  }
  sealed class Job {
    public string Input, Output, Status="Gereed om te starten";
    public ListViewItem Row;
  }
  sealed class MainForm : Form {
    readonly List<Job> jobs = new List<Job>();
    readonly object processLock=new object();
    Process current;
    volatile bool cancel;
    bool running;
    string folder="", tempDir;
    readonly ListView list=new ListView();
    readonly Label state=new Label(), outputLabel=new Label(), percent=new Label();
    readonly Meter progress=new Meter();
    readonly Button add=new Button(), clear=new Button(), browse=new Button(), start=new Button(), open=new Button();
    readonly Card drop=new Card();
    readonly CheckBox audioOption=new CheckBox();
    readonly Panel root=new Panel();

    public MainForm() {
      Text="CYD Video Studio"; BackColor=Theme.Back; ForeColor=Theme.Text;
      Font=new Font("Segoe UI",10); StartPosition=FormStartPosition.CenterScreen;
      MinimumSize=new Size(740,550); Size=new Size(940,690);
      AutoScaleMode=AutoScaleMode.Dpi;
      root.Dock=DockStyle.Fill;root.Padding=new Padding(24);root.BackColor=Theme.Back;Controls.Add(root);
      var grid=new TableLayoutPanel {Dock=DockStyle.Fill,ColumnCount=1,RowCount=6,BackColor=Theme.Back};
      grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
      grid.RowStyles.Add(new RowStyle(SizeType.Absolute,76));
      grid.RowStyles.Add(new RowStyle(SizeType.Absolute,116));
      grid.RowStyles.Add(new RowStyle(SizeType.Absolute,44));
      grid.RowStyles.Add(new RowStyle(SizeType.Percent,100));
      grid.RowStyles.Add(new RowStyle(SizeType.Absolute,62));
      grid.RowStyles.Add(new RowStyle(SizeType.Absolute,72));
      root.Controls.Add(grid);
      var header=new Panel {Dock=DockStyle.Fill};
      var title=LabelAt("CYD Video Studio",new Font("Segoe UI Semibold",24),Theme.Text,0,0);
      var sub=LabelAt("H.264  ·  176 × 144  ·  10 fps  ·  CYD audio",new Font("Segoe UI",10),Theme.Muted,2,43);
      header.Controls.Add(title);header.Controls.Add(sub);
      var licenses=new LinkLabel {Text="Licenties",AutoSize=true,ForeColor=Theme.Accent,LinkColor=Theme.Accent,Anchor=AnchorStyles.Top|AnchorStyles.Right};
      licenses.Location=new Point(header.Width-75,14);
      header.Resize+=(s,e)=>{licenses.Left=header.Width-licenses.Width-4;};
      licenses.Click+=(s,e)=>ShowLicenses();header.Controls.Add(licenses);grid.Controls.Add(header,0,0);
      drop.Dock=DockStyle.Fill;drop.Margin=new Padding(0,0,0,10);drop.Fill=Color.FromArgb(34,45,68);
      var dropTitle=LabelAt("↓  Sleep je video's hierheen",new Font("Segoe UI Semibold",16),Theme.Text,0,18);
      var dropSub=LabelAt("Of klik om bestanden te kiezen",new Font("Segoe UI",10),Theme.Accent,0,51);
      dropTitle.Dock=DockStyle.Top;dropTitle.Height=35;dropTitle.TextAlign=ContentAlignment.MiddleCenter;
      dropSub.Dock=DockStyle.Top;dropSub.Height=26;dropSub.TextAlign=ContentAlignment.MiddleCenter;
      dropTitle.AutoSize=dropSub.AutoSize=false;
      dropTitle.BackColor=dropSub.BackColor=Color.Transparent;
      drop.Padding=new Padding(8,14,8,8);
      drop.Controls.Add(dropSub);drop.Controls.Add(dropTitle);
      HookDrop(drop);grid.Controls.Add(drop,0,1);
      var toolbar=new FlowLayoutPanel {Dock=DockStyle.Fill,WrapContents=false,Margin=Padding.Empty};
      StyleButton(add,"+ Bestanden",false,135);StyleButton(clear,"Lijst wissen",false,118);
      add.Click+=(s,e)=>Choose();clear.Click+=(s,e)=>{if(!running){jobs.Clear();list.Items.Clear();UpdateState("Lijst gewist");}};
      audioOption.Text="Geluid meenemen";audioOption.Checked=true;
      audioOption.ForeColor=Theme.Text;audioOption.AutoSize=true;audioOption.Margin=new Padding(12,9,0,0);
      toolbar.Controls.Add(add);toolbar.Controls.Add(clear);toolbar.Controls.Add(audioOption);grid.Controls.Add(toolbar,0,2);
      list.Dock=DockStyle.Fill;list.View=View.Details;list.FullRowSelect=true;list.GridLines=false;
      list.BackColor=Theme.Card;list.ForeColor=Theme.Text;list.BorderStyle=BorderStyle.None;
      list.OwnerDraw=true;
      list.DrawColumnHeader+=(s,e)=>{
        using(var b=new SolidBrush(Theme.Card))e.Graphics.FillRectangle(b,e.Bounds);
        using(var pen=new Pen(Theme.Line))e.Graphics.DrawLine(pen,e.Bounds.Left,e.Bounds.Bottom-1,e.Bounds.Right,e.Bounds.Bottom-1);
        TextRenderer.DrawText(e.Graphics,e.Header.Text,Font,Rectangle.Inflate(e.Bounds,-8,0),Theme.Muted,TextFormatFlags.VerticalCenter|TextFormatFlags.EndEllipsis);
      };
      list.DrawItem+=(s,e)=>{if(list.View!=View.Details)e.DrawDefault=true;};
      list.DrawSubItem+=(s,e)=>{
        Color back=e.Item.Selected?Color.FromArgb(49,66,103):Theme.Card;
        using(var b=new SolidBrush(back))e.Graphics.FillRectangle(b,e.Bounds);
        TextRenderer.DrawText(e.Graphics,e.SubItem.Text,Font,Rectangle.Inflate(e.Bounds,-8,0),Theme.Text,TextFormatFlags.VerticalCenter|TextFormatFlags.EndEllipsis);
      };
      list.Columns.Add("Videobestand",350);list.Columns.Add("Status",180);list.Columns.Add("Uitvoer",260);
      list.Resize+=(s,e)=>{if(list.ClientSize.Width>300){list.Columns[0].Width=(int)(list.ClientSize.Width*.43);list.Columns[1].Width=(int)(list.ClientSize.Width*.24);list.Columns[2].Width=list.ClientSize.Width-list.Columns[0].Width-list.Columns[1].Width-5;}};
      grid.Controls.Add(list,0,3);
      var dest=new Panel {Dock=DockStyle.Fill};
      outputLabel.Text="Uitvoer: naast het origineel";outputLabel.ForeColor=Theme.Muted;
      outputLabel.AutoEllipsis=true;outputLabel.SetBounds(0,15,570,26);
      outputLabel.Anchor=AnchorStyles.Left|AnchorStyles.Right|AnchorStyles.Top;
      StyleButton(browse,"Map kiezen",false,120);browse.Anchor=AnchorStyles.Top|AnchorStyles.Right;
      browse.SetBounds(0,10,120,34);dest.Resize+=(s,e)=>{browse.Left=dest.Width-120;outputLabel.Width=Math.Max(100,dest.Width-135);};
      browse.Click+=(s,e)=>{using(var d=new FolderBrowserDialog()){d.Description="Kies de uitvoermap";if(d.ShowDialog(this)==DialogResult.OK){folder=d.SelectedPath;outputLabel.Text="Uitvoer: "+folder;}}};
      dest.Controls.Add(outputLabel);dest.Controls.Add(browse);grid.Controls.Add(dest,0,4);
      var bottom=new Panel {Dock=DockStyle.Fill};
      state.ForeColor=Theme.Muted;state.SetBounds(0,0,420,22);state.AutoEllipsis=true;
      percent.ForeColor=Theme.Accent;percent.Text="0%";percent.SetBounds(0,29,44,22);
      progress.SetBounds(48,31,340,15);
      StyleButton(start,"Start conversie",true,160);StyleButton(open,"Open map",false,100);
      start.Click+=(s,e)=>{if(running)Cancel();else Start();};open.Click+=(s,e)=>OpenFolder();
      bottom.Controls.Add(state);bottom.Controls.Add(percent);bottom.Controls.Add(progress);bottom.Controls.Add(start);bottom.Controls.Add(open);
      bottom.Resize+=(s,e)=>{
        start.SetBounds(bottom.Width-160,10,160,40);open.SetBounds(bottom.Width-270,10,100,40);
        state.Width=Math.Max(100,bottom.Width-280);progress.Width=Math.Max(70,bottom.Width-330);
      };
      grid.Controls.Add(bottom,0,5);
      UpdateState("Klaar voor conversie");
      FormClosing+=(s,e)=>{if(running){e.Cancel=true;Cancel();}};
      FormClosed+=(s,e)=>{try{if(tempDir!=null && Directory.Exists(tempDir))Directory.Delete(tempDir,true);}catch{}};
    }
    static Label LabelAt(string text,Font font,Color color,int x,int y) {
      return new Label {Text=text,Font=font,ForeColor=color,AutoSize=true,Location=new Point(x,y)};
    }
    static void StyleButton(Button b,string text,bool primary,int width) {
      b.Text=text;b.Width=width;b.Height=34;b.FlatStyle=FlatStyle.Flat;
      b.FlatAppearance.BorderColor=primary?Theme.Accent:Theme.Line;
      b.BackColor=primary?Theme.Accent:Theme.Card;b.ForeColor=primary?Theme.Back:Theme.Text;
      b.Font=new Font("Segoe UI Semibold",10);b.Cursor=Cursors.Hand;b.Margin=new Padding(0,2,8,2);
    }
    void HookDrop(Control c) {
      c.AllowDrop=true;
      c.DragEnter+=(s,e)=>{e.Effect=!running && e.Data.GetDataPresent(DataFormats.FileDrop)?DragDropEffects.Copy:DragDropEffects.None;};
      c.DragDrop+=(s,e)=>{if(!running)AddFiles((string[])e.Data.GetData(DataFormats.FileDrop));};
      c.Click+=(s,e)=>{if(!running)Choose();};
      foreach(Control child in c.Controls)HookDrop(child);
    }
    void Choose() {
      using(var d=new OpenFileDialog()) {
        d.Title="Kies video's";d.Multiselect=true;d.Filter="Videobestanden|*.mp4;*.m4v;*.mov;*.mkv;*.avi;*.webm;*.wmv;*.mpeg;*.mpg;*.ts;*.mts;*.flv|Alle bestanden|*.*";
        if(d.ShowDialog(this)==DialogResult.OK)AddFiles(d.FileNames);
      }
    }
    void AddFiles(string[] files) {
      foreach(string p in files) {
        if(!File.Exists(p)||jobs.Exists(item=>String.Equals(item.Input,p,StringComparison.OrdinalIgnoreCase)))continue;
        var j=new Job {Input=p};j.Row=new ListViewItem(Path.GetFileName(p));
        j.Row.SubItems.Add(j.Status);j.Row.SubItems.Add("");j.Row.Tag=j;jobs.Add(j);list.Items.Add(j.Row);
      }
      UpdateState(jobs.Count+" bestand(en) in de lijst");
    }
    void UpdateState(string text){state.Text=text;}
    void Ui(Action a){if(!IsDisposed && IsHandleCreated)BeginInvoke(a);}
    void SetRunning(bool value) {
      running=value;add.Enabled=clear.Enabled=browse.Enabled=audioOption.Enabled=!value;drop.Enabled=!value;
      start.Text=value?"Annuleren":"Start conversie";
    }
    void ShowLicenses() {
      try {
        string dir=Path.Combine(Path.GetTempPath(),"CydLicenses-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(dir);
        string file=Path.Combine(dir,"Licenties.txt");
        using(var output=File.Create(file)) {
          foreach(string name in new[]{"CydConverter.ffmpeg-source.txt","CydConverter.ffmpeg-license.txt"}) {
            using(var input=Assembly.GetExecutingAssembly().GetManifestResourceStream(name)) {
              if(input!=null){input.CopyTo(output);byte[] gap=Encoding.UTF8.GetBytes("\r\n\r\n");output.Write(gap,0,gap.Length);}
            }
          }
        }
        Process.Start("notepad.exe",Quote(file));
      } catch(Exception ex){MessageBox.Show(this,ex.Message,"Licenties");}
    }
    string Ffmpeg() {
      if(tempDir!=null)return Path.Combine(tempDir,"ffmpeg.exe");
      using(Stream input=Assembly.GetExecutingAssembly().GetManifestResourceStream("CydConverter.ffmpeg.exe")) {
        if(input!=null) {
          tempDir=Path.Combine(Path.GetTempPath(),"CydVideoStudio-"+Guid.NewGuid().ToString("N"));
          Directory.CreateDirectory(tempDir);string p=Path.Combine(tempDir,"ffmpeg.exe");
          using(var f=File.Create(p))input.CopyTo(f);return p;
        }
      }
      string local=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"ffmpeg.exe");
      if(File.Exists(local))return local;
      throw new FileNotFoundException("FFmpeg ontbreekt in deze versie.");
    }
    static string Quote(string s) {
      var b=new StringBuilder("\"");int slashes=0;
      foreach(char c in s) {
        if(c=='\\'){slashes++;continue;}
        if(c=='\"'){b.Append('\\',slashes*2+1);b.Append(c);}
        else {b.Append('\\',slashes);b.Append(c);}slashes=0;
      }
      b.Append('\\',slashes*2);b.Append('"');return b.ToString();
    }
    static string UniqueOutput(string input,string dest) {
      string stem=Path.GetFileNameWithoutExtension(input)+"_CYD";
      string p=Path.Combine(dest,stem+".mp4");int i=2;
      while(File.Exists(p) || File.Exists(Path.ChangeExtension(p,".wav")))p=Path.Combine(dest,stem+"_"+(i++)+".mp4");
      return p;
    }
    void Start() {
      if(jobs.Count==0){Choose();return;}
      string exe;
      try{exe=Ffmpeg();}catch(Exception ex){MessageBox.Show(this,ex.Message,"CYD Video Studio");return;}
      var queue=new List<Job>(jobs.FindAll(item=>item.Status!="Klaar"));
      if(queue.Count==0){UpdateState("Alle bestanden zijn al geconverteerd");return;}
      string dest=folder;bool withAudio=audioOption.Checked;cancel=false;SetRunning(true);progress.Value=0;percent.Text="0%";
      var t=new Thread(()=>ConvertQueue(exe,queue,dest,withAudio));t.IsBackground=true;t.Start();
    }
    void Cancel() {
      cancel=true;UpdateState("Conversie wordt gestopt...");
      lock(processLock){try{if(current!=null && !current.HasExited)current.Kill();}catch{}}
    }
    void MakeWave(string exe,string input,string output) {
      var info=new ProcessStartInfo(exe,"-hide_banner -loglevel error -nostdin -y -i "+Quote(input)+
        " -map 0:a:0 -vn -af aresample=async=1:first_pts=0 -ac 1 -ar 22050 -c:a pcm_s16le "+Quote(output));
      info.UseShellExecute=false;info.CreateNoWindow=true;info.RedirectStandardError=true;
      using(var p=new Process()){
        p.StartInfo=info;
        lock(processLock){if(cancel)throw new OperationCanceledException();p.Start();current=p;}
        string err=p.StandardError.ReadToEnd();p.WaitForExit();
        lock(processLock){current=null;}
        if(cancel)throw new OperationCanceledException();
        if(p.ExitCode!=0 || !File.Exists(output))throw new Exception("Geluid omzetten mislukt. "+err);
      }
    }
    void ConvertQueue(string exe,List<Job> queue,string dest,bool withAudio) {
      int done=0,failed=0;
      foreach(Job j in queue) {
        if(cancel)break;
        string partial=null,partialWav=null,movedWav=null;
        try {
          string dir=String.IsNullOrEmpty(dest)?Path.GetDirectoryName(j.Input):dest;
          Directory.CreateDirectory(dir);string target=UniqueOutput(j.Input,dir);
          partial=Path.Combine(dir,Guid.NewGuid().ToString("N")+".partial.mp4");
          string filter="scale=176:144:force_original_aspect_ratio=decrease:force_divisible_by=2,pad=176:144:(ow-iw)/2:(oh-ih)/2,setsar=1,fps=10";
          var info=new ProcessStartInfo(exe,"-hide_banner -nostdin -y -i "+Quote(j.Input)+
            " -map 0:v:0 "+(withAudio?"-map 0:a:0? -c:a aac -ac 1 -ar 22050 -b:a 48k ":"-an ")+"-sn -dn -vf "+Quote(filter)+
            " -c:v libx264 -profile:v baseline -level:v 1.1 -pix_fmt yuv420p -x264-params ref=1:bframes=0:cabac=0:keyint=20"+
            " -preset veryfast -crf 26 -movflags +faststart -tag:v avc1 -progress pipe:1 -nostats "+Quote(partial));
          info.UseShellExecute=false;info.CreateNoWindow=true;info.RedirectStandardOutput=true;info.RedirectStandardError=true;
          double duration=0;string lastError="";bool hasAudio=false;
          using(var p=new Process()) {
            p.StartInfo=info;
            p.ErrorDataReceived+=(s,e)=>{
              if(e.Data==null)return;
              if(Regex.IsMatch(e.Data,@"Stream #.*Audio:"))hasAudio=true;
              Match m=Regex.Match(e.Data,@"Duration:\s*(\d+):(\d+):(\d+(?:\.\d+)?)");
              if(m.Success){double h,mi,sec;if(Double.TryParse(m.Groups[1].Value,out h)&&Double.TryParse(m.Groups[2].Value,out mi)&&Double.TryParse(m.Groups[3].Value,System.Globalization.NumberStyles.Float,System.Globalization.CultureInfo.InvariantCulture,out sec))duration=h*3600+mi*60+sec;}
              if(e.Data.Trim().Length>0)lastError=e.Data.Trim();
            };
            lock(processLock){if(cancel)throw new OperationCanceledException();p.Start();current=p;}
            p.BeginErrorReadLine();
            Ui(()=>{j.Status="Converteren";j.Row.SubItems[1].Text=j.Status;UpdateState(Path.GetFileName(j.Input));progress.Value=0;percent.Text="0%";});
            string line;int last=-1;
            while((line=p.StandardOutput.ReadLine())!=null) {
              if(line.StartsWith("out_time_us=") && duration>0) {
                long us;if(Int64.TryParse(line.Substring(12),out us)) {
                  int pc=Math.Max(0,Math.Min(99,(int)(us/1000000.0/duration*100)));
                  if(pc!=last){last=pc;int v=pc;Ui(()=>{progress.Value=v;percent.Text=v+"%";});}
                }
              }
            }
            p.WaitForExit();lock(processLock){current=null;}
            if(cancel)throw new OperationCanceledException();
            if(p.ExitCode!=0 || !File.Exists(partial))throw new Exception("Geen bruikbaar videobeeld of conversiefout. "+lastError);
          }
          if(withAudio && hasAudio) {
            partialWav=Path.ChangeExtension(partial,".wav");
            Ui(()=>{j.Row.SubItems[1].Text="Geluid maken";UpdateState("Geluid voor CYD maken...");});
            MakeWave(exe,partial,partialWav);
            string wavTarget=Path.ChangeExtension(target,".wav");
            File.Move(partialWav,wavTarget);partialWav=null;movedWav=wavTarget;
          }
          File.Move(partial,target);partial=null;movedWav=null;done++;
          string final=target;
          Ui(()=>{j.Status="Klaar";j.Output=final;j.Row.SubItems[1].Text=j.Status;j.Row.SubItems[2].Text=Path.GetFileName(final);progress.Value=100;percent.Text="100%";});
        } catch(Exception ex) {
          if(partial!=null){try{File.Delete(partial);}catch{}}
          if(partialWav!=null){try{File.Delete(partialWav);}catch{}}
          if(movedWav!=null){try{File.Delete(movedWav);}catch{}}
          bool stopped=cancel || ex is OperationCanceledException;
          if(!stopped)failed++;
          string msg=stopped?"Geannuleerd":"Mislukt";
          Ui(()=>{j.Status=msg;j.Row.SubItems[1].Text=msg;j.Row.SubItems[2].Text=stopped?"":ex.Message;});
          lock(processLock){current=null;}
          if(stopped)break;
        }
      }
      int d=done,f=failed;
      Ui(()=>{SetRunning(false);UpdateState(cancel?"Gestopt":d+" klaar, "+f+" mislukt");});
    }
    void OpenFolder() {
      string dir=folder;
      if(String.IsNullOrEmpty(dir)) {
        Job j=jobs.Find(x=>x.Output!=null);
        dir=j!=null?Path.GetDirectoryName(j.Output):jobs.Count>0?Path.GetDirectoryName(jobs[0].Input):null;
      }
      if(dir!=null && Directory.Exists(dir))Process.Start("explorer.exe",Quote(dir));
      else UpdateState("Kies eerst een uitvoermap");
    }
  }
}
