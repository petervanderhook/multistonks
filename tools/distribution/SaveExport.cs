using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace Multistonks {
// Separate entry point for players who need to capture a failure before updating.
internal static class SaveExporter {
 [STAThread] public static void Main() {
  Application.EnableVisualStyles();
  Application.SetCompatibleTextRenderingDefault(false);
  try { App.ShowSaveExport(null,null,null); }
  catch(Exception e) { MessageBox.Show(e.Message,"MultiStonks save export",MessageBoxButtons.OK,MessageBoxIcon.Error); }
 }
}

public static partial class App {
 // Never recurse through a profile. Connection keys, host data and update
 // credentials are outside these exact native save and checkpoint paths.
 static IEnumerable<string> SaveFiles(string profile) {
  const string native="l/STONKS_9800/";
  for(int i=0;i<16;i++) {
   var slot=native+"saveslot_"+i+"/";
   var directory=Path.Combine(profile,Relative(slot.TrimEnd('/')));
   OrdinaryAncestors(directory);
   if(!Directory.Exists(directory))continue;
   foreach(var path in Directory.EnumerateFiles(directory,"*.save")) {
    var name=Path.GetFileName(path);
    if(Regex.IsMatch(name,@"\A(auto|manual|quick)_[0-9]{1,16}\.save\z"))yield return slot+name;
   }
  }
  foreach(var file in new[]{native+"savedb.9800",native+"settings.ini","client-checkpoints/client-checkpoint.sqlite3",
      "client-checkpoints/client-checkpoint.sqlite3-wal","client-checkpoints/client-checkpoint.sqlite3-journal"}) {
   var path=Path.Combine(profile,Relative(file));
   OrdinaryAncestors(Path.GetDirectoryName(path));
   if(File.Exists(path))yield return file;
  }
 }

 const string BridgeLog="native-bridge.log";
 // One log covers every profile. Preserve the sequence around failed restores
 // while excluding credential-bearing lines and the repeated installation path.
 static readonly Regex SensitiveLine=new Regex(
  @"(?:password|passwd|token|secret|authorization|credential|invite|private[_-]?key|api[_-]?key|join[_-]?key)[""']?\s*[:=]|\bbearer\s+|\b(?:github_pat_|gh[pousr]_)|[0-9a-f]{64,}",
  RegexOptions.IgnoreCase|RegexOptions.CultureInvariant|RegexOptions.Compiled);
 static readonly Regex WorkingDirectory=new Regex(@"working_directory=.*?(?= asset_argument=|$)",RegexOptions.Compiled);
 static readonly Regex RestoreFailure=new Regex(@"^[0-9]+ native_client_rejoin rejected stage=([a-z0-9_]{1,80}) whole_actor_ready=0$");
 static string AddBridgeLog(ZipArchive zip,string root,Queue<string> failures) {
  var path=Path.Combine(Game(root),BridgeLog);
  FileStream log;
  try {
   OrdinaryAncestors(Game(root)); OrdinaryFile(path);
   log=File.Open(path,FileMode.Open,FileAccess.Read,FileShare.Read);
  } catch(IOException){return "unavailable";}
    catch(UnauthorizedAccessException){return "unavailable";}
    catch(InvalidOperationException){return "unavailable";}
  using(log) {
   if(log.Length==0)return "empty";
   const int limit=128*1024*1024;
   bool tail=log.Length>limit;
   if(tail)log.Seek(-limit-1,SeekOrigin.End);
   var entry=zip.CreateEntry(BridgeLog,CompressionLevel.Fastest);
   using(var input=new StreamReader(log,Utf8))
   using(var writer=new StreamWriter(entry.Open(),Utf8)) {
    if(tail)input.ReadLine(); // Skip the partial first line.
    string line;
    while((line=input.ReadLine())!=null) {
     var failure=RestoreFailure.Match(line);
     if(failure.Success) {
      if(failures.Count==8)failures.Dequeue();
      failures.Enqueue(failure.Groups[1].Value);
     }
     writer.WriteLine(SensitiveLine.IsMatch(line)?"[sensitive line removed]":WorkingDirectory.Replace(line,"working_directory=[hidden]"));
    }
   }
   return tail?"last 128 MiB":"included";
  }
 }

 static string ProfilePath(string root,WorldSave world) {return Path.Combine(root,"p","c-"+world.id);}
 static string ExportSave(string root,string id,string destination) {
  var state=State(root);
  var world=state.worlds.Single(w=>w.id==id);
  var profile=ProfilePath(root,world);
  OrdinaryAncestors(profile);
  Idle(root);
  var path=Path.GetFullPath(destination);
  Need(!Under(path,root)&&String.Equals(Path.GetExtension(path),".zip",StringComparison.OrdinalIgnoreCase),
       "Save the ZIP outside the MultiStonks installation.");
  var guard=Path.Combine(profile,"mp-profile.lock");
  if(File.Exists(guard))OrdinaryFile(guard);
  using(var held=File.Exists(guard)?File.Open(guard,FileMode.Open,FileAccess.Read,FileShare.None):null) {
   var files=SaveFiles(profile).Take(1025).ToArray();
   Need(files.Length<=1024,"This profile contains too many save files.");
   int saves=files.Count(f=>f.EndsWith(".save",StringComparison.Ordinal));
   bool checkpoints=files.Contains("client-checkpoints/client-checkpoint.sqlite3");
   Need(saves>0||checkpoints,"No saves or recovery records found. Choose another multiplayer profile.");
   int build=0;
   var package=Path.Combine(root,"package.json");
   if(File.Exists(package))build=BuildNumber(Read<Package>(package).version);
   string logStatus;
   // Publish the archive only after closing it. File.Move never replaces an existing ZIP.
   var temp=path+"."+Guid.NewGuid().ToString("N")+".tmp";
   var output=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None);
   try {
    using(output)
    using(var zip=new ZipArchive(output,ZipArchiveMode.Create)) {
     long remaining=512L*1024*1024;
     foreach(var file in files) {
      var source=Path.Combine(profile,Relative(file));
      OrdinaryFile(source);
      using(var input=File.Open(source,FileMode.Open,FileAccess.Read,FileShare.Read)) {
       remaining-=input.Length;
       Need(remaining>=0,"The profile exceeds the 512 MB export limit.");
       var entry=zip.CreateEntry(file,CompressionLevel.Fastest);
       var time=File.GetLastWriteTime(source);
       if(time.Year>=1980&&time.Year<=2107)entry.LastWriteTime=time;
       using(var stream=entry.Open())input.CopyTo(stream);
      }
     }
     var failures=new Queue<string>();
     logStatus=AddBridgeLog(zip,root,failures);
     var report=new {schema=1,edition=state.edition,build=build,saves=saves,checkpoints=checkpoints,
       bridgeLog=logStatus,recentInstallationRestoreFailuresNewestFirst=failures.Reverse().ToArray()};
     using(var writer=new StreamWriter(zip.CreateEntry("report.json").Open(),Utf8))writer.Write(Json.Serialize(report));
    }
    File.Move(temp,path);
   } finally {if(File.Exists(temp))File.Delete(temp);}
   return (saves==0?"Recovery records only":saves+(saves==1?" save file":" save files"))+"\n"+BridgeLog+" — "+logStatus;
  }
 }

 internal static void ShowSaveExport(IWin32Window parent,string root,string selected) {
  root=Full(root??DefaultRoot);
  Need(File.Exists(StatePath(root)),"No MultiStonks installation found for this Windows user.");
  var state=State(root);
  Need(state.worlds.Count>0,"No multiplayer profiles found.");
  using(var form=new Form {Text="MultiStonks save export",Icon=System.Drawing.Icon.ExtractAssociatedIcon(Image),
    ClientSize=new System.Drawing.Size(510,234),StartPosition=parent==null?FormStartPosition.CenterScreen:FormStartPosition.CenterParent,
    FormBorderStyle=FormBorderStyle.FixedDialog,MaximizeBox=false,MinimizeBox=false}) {
   var list=new ComboBox {Left=16,Top=41,Width=478,DropDownStyle=ComboBoxStyle.DropDownList};
   foreach(var world in state.worlds) {
    var label=world.name+(String.IsNullOrEmpty(world.game)?"":" ("+world.game+")");
    if(label.Length>40)label=label.Substring(0,39)+"…";
    var profile=ProfilePath(root,world);
    try {
     var latest=SaveFiles(profile).Where(f=>f.EndsWith(".save",StringComparison.Ordinal))
       .Select(f=>File.GetLastWriteTime(Path.Combine(profile,Relative(f)))).DefaultIfEmpty().Max();
     label=(latest==default(DateTime)?"No save file":latest.ToString("yyyy-MM-dd HH:mm"))+"  •  "+label;
    } catch(Exception){label+="  •  Unavailable";}
    list.Items.Add(label);
   }
   list.SelectedIndex=Math.Max(0,state.worlds.FindIndex(w=>w.id==(selected??state.selectedProfile)));
   var cancel=new Button {Text="Cancel",Left=242,Top=184,Width=110,Height=32,DialogResult=DialogResult.Cancel};
   var save=new Button {Text="Save ZIP…",Left=362,Top=184,Width=132,Height=32};
   form.Controls.AddRange(new Control[]{new Label{Text="Last save and multiplayer profile",Left=16,Top=16,Width=476},list,
    new Label{Left=16,Top=82,Width=478,Height=94,Text="Includes this profile’s saves, settings and recovery records, plus native-bridge.log from all profiles. May contain player names, file paths and connection details.\n\nShare privately. Nothing is uploaded."},cancel,save});
   form.AcceptButton=save;form.CancelButton=cancel;
   save.Click+=(s,e)=>{
    using(var picker=new SaveFileDialog {Title="Export multiplayer save",Filter="ZIP archive (*.zip)|*.zip",DefaultExt="zip",
      FileName="MultiStonks-save-"+DateTime.Now.ToString("yyyyMMdd-HHmmss")+".zip",RestoreDirectory=true}) {
     if(picker.ShowDialog(form)!=DialogResult.OK)return;
     try {
      form.UseWaitCursor=true;
      Need(!File.Exists(picker.FileName),"Choose a new file name to keep the existing ZIP.");
      var summary=ExportSave(root,state.worlds[list.SelectedIndex].id,picker.FileName);
      MessageBox.Show(form,summary+"\n\n"+picker.FileName,"MultiStonks save export");
      form.DialogResult=DialogResult.OK;
     } catch(Exception error){MessageBox.Show(form,error.Message,"Save export failed",MessageBoxButtons.OK,MessageBoxIcon.Error);}
     finally{form.UseWaitCursor=false;}
    }
   };
   form.ShowDialog(parent);
  }
 }
}
}
