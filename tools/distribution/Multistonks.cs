// Windows-only installer/launcher. Game assets are copied from the user's own
// supported installation. This program never reads invites or game save bodies.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;

namespace Multistonks {
public sealed class PayloadFile { public string name; public string sha256; }
public sealed class Package { public int schema; public string version; public List<PayloadFile> files; }
public sealed class OwnedFile { public string path; public string sha256; }
public sealed class WorldSave { public string id; public string name; }
public sealed class InstallState {
 public int schema=1; public string edition; public string originalDirectory; public string executableSha256;
 public string originalExecutableSha256; public string originalDataSha256;
 public string selectedProfile;
 public List<OwnedFile> files=new List<OwnedFile>(); public List<WorldSave> worlds=new List<WorldSave>();
}
public static partial class App {
 static readonly JavaScriptSerializer Json=new JavaScriptSerializer { MaxJsonLength=1048576, RecursionLimit=16 };
 static readonly UTF8Encoding Utf8=new UTF8Encoding(false);
 static readonly string[] AssetDirectories={"backgrounds","karaoke","music","names","palette"};
 static readonly string[] AssetFiles={"STONKS-9800.exe","data.win","control.ini","options.ini","stonks.csv","layout.xml","default480x480.png","Logo.png","SmallLogo.png","SplashScreen.png","Square480x480Logo.png","StoreLogo.png","splash.png","steam_api64.dll","Steamworks_x64.dll","Galaxy64.dll","GOG_x64.dll","window_taskbar_x64.dll","credits_assets.txt","scribble_license.txt","THIRD_PARTY_NOTICES.txt"};
 // Required current runtime adapters and measured native trace suppression.
 // No fixtures, per-share trace, legacy actor simulations or local test aliases.
 static readonly string[] RuntimeFlags={"native-clock-probe.enabled","native-session-probe.enabled","native-client-characters.enabled","native-client-trades.enabled","native-trusted-client-days.enabled","native-property-market.enabled","native-host-worker.enabled","native-host-retirement.enabled","native-multiplayer-world.enabled","native-world-evidence.enabled","native-save-evidence.enabled","native-generation-evidence.enabled","native-client-checkpoint-evidence.enabled","native-client-checkpoint-store.enabled","native-client-checkpoint-resume.enabled","native-day-timing.enabled","native-day-fast-trace.enabled","native-day-fast-company-trace.enabled","native-day-quiet-settlement.enabled","native-day-quiet-console.enabled"};
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern IntPtr LoadLibraryEx(string file,IntPtr reserved,uint flags);
 [DllImport("kernel32.dll",CharSet=CharSet.Ansi)] static extern IntPtr GetProcAddress(IntPtr module,string name);
 [DllImport("kernel32.dll")] static extern bool FreeLibrary(IntPtr module);
 [UnmanagedFunctionPointer(CallingConvention.Cdecl,CharSet=CharSet.Unicode)] delegate int ProbeBuild([MarshalAs(UnmanagedType.LPWStr)] string executable);
 static string Image { get { return Process.GetCurrentProcess().MainModule.FileName; } }
 static string PackageRoot { get { return Path.GetDirectoryName(Image); } }
 static string StatePath(string root) { return Path.Combine(root,"installation.json"); }
 static string PendingUpdate(string root) { return Path.Combine(root,"pending-update.json"); }
 static void RequireComplete(string root) {
  Need(!File.Exists(PendingUpdate(root)),"An update is unfinished. Open the same extracted package and choose Update multiplayer again.");
 }
 static string Game(string root) { return Path.Combine(root,"game"); }
 static string Exe(string root) { return Path.Combine(Game(root),"STONKS-9800.exe"); }
 static void Need(bool condition,string message) { if(!condition) throw new InvalidOperationException(message); }
 public static string Full(string value) {
  Need(!String.IsNullOrWhiteSpace(value),"A folder is required."); var result=Path.GetFullPath(value).TrimEnd(Path.DirectorySeparatorChar);
  Need(result.Length>3 && result.Length<220 && result[1]==':',"Choose a normal local Windows folder."); return result;
 }
 static bool Under(string path,string parent) { return path.StartsWith(parent.TrimEnd('\\')+"\\",StringComparison.OrdinalIgnoreCase); }
 static void OrdinaryAncestors(string path) {
  var item=new DirectoryInfo(path); while(item!=null) { if(item.Exists) Need((item.Attributes&FileAttributes.ReparsePoint)==0,"Linked folders are not supported: "+item.FullName); item=item.Parent; }
 }
 static void OrdinaryFile(string path) { Need(File.Exists(path) && (File.GetAttributes(path)&(FileAttributes.Directory|FileAttributes.ReparsePoint))==0,"Expected an ordinary file: "+path); }
 static string Hash(string path) { OrdinaryFile(path); using(var stream=File.Open(path,FileMode.Open,FileAccess.Read,FileShare.Read)) using(var sha=SHA256.Create()) return Hex(sha.ComputeHash(stream)); }
 static string Hex(byte[] bytes) { return BitConverter.ToString(bytes).Replace("-","").ToLowerInvariant(); }
 static T Read<T>(string path) { OrdinaryFile(path); Need(new FileInfo(path).Length<=1048576,"Metadata file is too large."); return Json.Deserialize<T>(File.ReadAllText(path,Utf8)); }
 static void WriteNew(string path,string text) { using(var output=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.Read)) { var bytes=Utf8.GetBytes(text); output.Write(bytes,0,bytes.Length); output.Flush(true); } }
 static void ReplaceState(string root,InstallState state) {
  var file=StatePath(root); var temp=file+"."+Guid.NewGuid().ToString("N")+".tmp"; WriteNew(temp,Json.Serialize(state));
  if(File.Exists(file)) { OrdinaryFile(file); File.Replace(temp,file,null); } else File.Move(temp,file);
 }
 static string Relative(string path) {
  Need(!String.IsNullOrEmpty(path)&&path.Length<220&&!Path.IsPathRooted(path)&&!path.Contains(':')&&!path.Contains('\\'),"Invalid package path.");
  Need(path.Split('/').All(p=>p.Length>0&&p!="."&&p!=".."),"Invalid package path."); return path.Replace('/',Path.DirectorySeparatorChar);
 }
 static bool ProgramAsset(string relative) {
  if(!relative.StartsWith("game/",StringComparison.Ordinal))return false;
  var inside=relative.Substring(5);
  return AssetFiles.Contains(inside)||RuntimeFlags.Contains(inside)
   ||new[]{"mods/Native/AurieCore.dll","mods/Aurie/YYToolkit.dll","mods/Aurie/StonksMultiplayer.dll","mods/stonks_multiplayer.meow","mods/mods_config.json"}.Contains(inside)
   ||AssetDirectories.Any(directory=>inside.StartsWith(directory+"/",StringComparison.Ordinal));
 }
 static InstallState State(string root,string metadataPath=null) {
  OrdinaryAncestors(root); var state=Read<InstallState>(metadataPath??StatePath(root)); Need(state.schema==1&&(state.edition=="Steam"||state.edition=="GOG")&&state.files!=null&&state.worlds!=null,"Unsupported installation metadata.");
  Need(state.worlds.Count<=128&&state.files.Count<=10000,"Installation metadata exceeds its limits.");
  foreach(var entry in state.files) { Relative(entry.path); Need(ProgramAsset(entry.path),"Metadata names a file outside installed game assets."); Need(entry.sha256!=null&&entry.sha256.Length==64,"Invalid installed-file hash."); }
  foreach(var world in state.worlds) Need(world.id!=null&&world.id.Length==16&&world.id.All(Uri.IsHexDigit)&&!String.IsNullOrWhiteSpace(world.name)&&world.name.Length<=64,"Invalid world entry.");
  return state;
 }
 static Package Payload(string folder) {
  OrdinaryAncestors(Path.Combine(folder,"payload")); var package=Read<Package>(Path.Combine(folder,"package.json")); Need(package.schema==1&&package.files!=null&&package.files.Count>=5&&package.files.Count<=32,"Unsupported mod package.");
  var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase); foreach(var file in package.files) {
   Need(!String.IsNullOrEmpty(file.name)&&file.name!="."&&file.name!=".."&&!file.name.Contains(':')&&file.name.IndexOfAny(Path.GetInvalidFileNameChars())<0&&Path.GetFileName(file.name)==file.name&&seen.Add(file.name),"Invalid package file name.");
   Need(Hash(Path.Combine(folder,"payload",file.name))==file.sha256,"Package file failed its checksum: "+file.name);
  }
  foreach(var required in new[]{"StonksMultiplayer.dll","stonks_multiplayer.meow","AurieCore.dll","AuriePatcher.exe","YYToolkit.dll"}) Need(seen.Contains(required),"Missing package file: "+required);
  return package;
 }
 static int Probe(string dll,string executable) {
  var module=LoadLibraryEx(dll,IntPtr.Zero,0x100|0x800); Need(module!=IntPtr.Zero,"The native mod could not load (Windows error "+Marshal.GetLastWin32Error()+"). Check the x64 Visual C++ runtime.");
  try { var pointer=GetProcAddress(module,"stonks_mp_probe_build"); Need(pointer!=IntPtr.Zero,"The mod build checker is missing."); return ((ProbeBuild)Marshal.GetDelegateForFunctionPointer(pointer,typeof(ProbeBuild)))(executable); } finally { FreeLibrary(module); }
 }
 static void Idle(string root) {
  var expected=Exe(root); foreach(var process in Process.GetProcessesByName("STONKS-9800")) using(process) {
   try { Need(!String.Equals(process.MainModule.FileName,expected,StringComparison.OrdinalIgnoreCase),"Close this multiplayer game and its hosted world before changing the installation."); }
   catch(System.ComponentModel.Win32Exception) { throw new InvalidOperationException("Could not verify a running game. Close it before changing the installation."); }
  }
 }
 static void AddOwned(string root,InstallState state,string destination) {
  Need(Under(destination,root),"Installation file escaped its folder."); state.files.Add(new OwnedFile {path=destination.Substring(root.Length+1).Replace('\\','/'),sha256=Hash(destination)});
 }
 static void CopyAsset(string source,string target,string root,InstallState state) {
  OrdinaryFile(source); OrdinaryAncestors(Path.GetDirectoryName(source)); Directory.CreateDirectory(Path.GetDirectoryName(target)); OrdinaryAncestors(Path.GetDirectoryName(target)); File.Copy(source,target,false); AddOwned(root,state,target);
 }
 static void CopyTree(string source,string destination,string root,InstallState state) {
  OrdinaryAncestors(source); foreach(var file in Directory.GetFiles(source)) CopyAsset(file,Path.Combine(destination,Path.GetFileName(file)),root,state);
  foreach(var directory in Directory.GetDirectories(source)) CopyTree(directory,Path.Combine(destination,Path.GetFileName(directory)),root,state);
 }
 static void CollectAssets(string source,string destination,Dictionary<string,string> files) {
  OrdinaryAncestors(source); foreach(var file in Directory.GetFiles(source)) { OrdinaryFile(file); files.Add(Path.Combine(destination,Path.GetFileName(file)),file); }
  foreach(var directory in Directory.GetDirectories(source)) CollectAssets(directory,Path.Combine(destination,Path.GetFileName(directory)),files);
 }
 static void KeepPackageFile(string source,string destination) {
  OrdinaryAncestors(Path.GetDirectoryName(destination)); if(File.Exists(destination)) Need(Hash(source)==Hash(destination),"A different setup package already exists in this folder. Use a new folder for this build."); else File.Copy(source,destination,false);
 }
 static string RetainedImage(string root,string hash) {
  Need(hash!=null&&hash.Length==64&&hash.All(Uri.IsHexDigit),"Invalid retained game hash."); return Path.Combine(root,"retained-runtime",hash.ToLowerInvariant()+".bin");
 }
 public static InstallState Install(string source,string root,string edition) {
  source=Full(source); root=Full(root); Need(edition=="Steam"||edition=="GOG","Choose Steam or GOG."); Need(root.Length<=90,"Choose a shorter installation path (90 characters maximum).");
  Need(!String.Equals(root,source,StringComparison.OrdinalIgnoreCase)&&!Under(root,source)&&!Under(source,root),"Keep the multiplayer installation separate from the original game."); OrdinaryAncestors(source); OrdinaryAncestors(root);
  Need(!File.Exists(StatePath(root)),"This destination already has a multiplayer installation. Launch it or choose a new folder."); Idle(root);
  Need(!File.Exists(Path.Combine(root,"incomplete-installation.json")),"An interrupted setup is preserved here. Remove that partial installation first, or choose a new folder.");
  var package=Payload(PackageRoot); var dll=Path.Combine(PackageRoot,"payload","StonksMultiplayer.dll"); Need(Probe(dll,Path.Combine(source,"STONKS-9800.exe"))==(edition=="Steam"?1:2),"Unsupported or changed game files. This build supports Steam 0.11.0.5 and GOG 0.11.0.5.");
  var originalExe=Hash(Path.Combine(source,"STONKS-9800.exe")); var originalData=Hash(Path.Combine(source,"data.win")); var state=new InstallState {edition=edition,originalDirectory=source,originalExecutableSha256=originalExe,originalDataSha256=originalData};
  var archive=Directory.Exists(root)?Directory.GetFiles(root,"uninstalled-*.json").OrderByDescending(Path.GetFileName,StringComparer.Ordinal).FirstOrDefault():null;
  InstallState previous=null;
  if(archive!=null) { previous=State(root,archive); Need(previous.edition==edition&&previous.originalExecutableSha256==originalExe&&previous.originalDataSha256==originalData,"Preserved worlds belong to a different game build. Choose a new folder."); state.worlds=previous.worlds; state.selectedProfile=previous.selectedProfile; if(previous.executableSha256!=null) { var retained=RetainedImage(root,previous.executableSha256); OrdinaryAncestors(Path.GetDirectoryName(retained)); Need(Hash(retained)==previous.executableSha256,"The retained game image changed. Existing profiles were preserved; use a new folder."); } }
  Need(!Directory.Exists(Game(root))||archive!=null,"This folder contains an unrecognized game copy. Choose a new folder.");
  var assets=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
  foreach(var name in AssetFiles) if(File.Exists(Path.Combine(source,name))) assets.Add(Path.Combine(Game(root),name),Path.Combine(source,name));
  foreach(var name in AssetDirectories) if(Directory.Exists(Path.Combine(source,name))) CollectAssets(Path.Combine(source,name),Path.Combine(Game(root),name),assets);
  var mappings=new Dictionary<string,string> {{"AurieCore.dll","mods/Native/AurieCore.dll"},{"YYToolkit.dll","mods/Aurie/YYToolkit.dll"},{"StonksMultiplayer.dll","mods/Aurie/StonksMultiplayer.dll"},{"stonks_multiplayer.meow","mods/stonks_multiplayer.meow"}};
  foreach(var mapping in mappings) assets.Add(Path.Combine(Game(root),Relative(mapping.Value)),Path.Combine(PackageRoot,"payload",mapping.Key));
  foreach(var target in assets.Keys.Concat(RuntimeFlags.Select(flag=>Path.Combine(Game(root),flag))).Concat(new[]{Path.Combine(Game(root),"mods","mods_config.json")})) { OrdinaryAncestors(Path.GetDirectoryName(target)); Need(!File.Exists(target)&&!Directory.Exists(target),"A preserved or changed file would be overwritten: "+target+". Choose a new installation folder."); }
  var own=Path.Combine(root,"Multistonks.exe"); if(File.Exists(own)) Need(Hash(own)==Hash(Image),"A different launcher already exists here. Choose a new folder.");
  if(archive!=null) Need(Hash(Path.Combine(root,"payload","StonksMultiplayer.dll"))==Hash(dll),"Preserved worlds require their original mod build. Use the matching package or a new folder.");
  try {
  Directory.CreateDirectory(root); Directory.CreateDirectory(Game(root)); Directory.CreateDirectory(Path.Combine(root,"p"));
  foreach(var asset in assets) CopyAsset(asset.Value,asset.Key,root,state);
  var config=Path.Combine(Game(root),"mods","mods_config.json"); WriteNew(config,"{\"schema_version\":3,\"mods\":[{\"name\":\"stonks_multiplayer\",\"enabled\":true,\"description\":\"\",\"author\":\"\",\"path\":\"mods/stonks_multiplayer.meow\"}]}"); AddOwned(root,state,config);
  foreach(var flag in RuntimeFlags) { var file=Path.Combine(Game(root),flag); WriteNew(file,""); AddOwned(root,state,file); }
  if(previous!=null&&previous.executableSha256!=null) File.Copy(RetainedImage(root,previous.executableSha256),Exe(root),true);
  else {
   var patcher=new ProcessStartInfo(Path.Combine(PackageRoot,"payload","AuriePatcher.exe"),'"'+Exe(root)+"\" \""+Path.Combine(Game(root),"mods","Native","AurieCore.dll")+"\" install") {UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true};
   using(var process=Process.Start(patcher)) { var stdout=process.StandardOutput.ReadToEndAsync(); var stderr=process.StandardError.ReadToEndAsync(); process.WaitForExit(); Task.WaitAll(stdout,stderr); Need(process.ExitCode==0,"The mod loader could not prepare its separate game copy."); }
  }
  Need(Probe(dll,Exe(root))==(edition=="Steam"?1:2),"The prepared game did not pass the supported-build check.");
  state.executableSha256=Hash(Exe(root)); state.files.Single(f=>f.path=="game/STONKS-9800.exe").sha256=state.executableSha256;
  Need(Hash(Path.Combine(source,"STONKS-9800.exe"))==originalExe&&Hash(Path.Combine(source,"data.win"))==originalData,"Original game files changed during installation.");
  // Aurie patching is not byte-deterministic. Profile bindings pin the entire
  // prepared image, so reinstall must restore this image rather than patch
  // another one and invalidate the user's existing character bindings.
  var retainedImage=RetainedImage(root,state.executableSha256); Directory.CreateDirectory(Path.GetDirectoryName(retainedImage)); KeepPackageFile(Exe(root),retainedImage);
  if(archive!=null) Need(state.worlds.All(world=>Read<Dictionary<string,object>>(Path.Combine(root,"p","c-"+world.id,"mp-profile.json"))["executableSha256"].Equals(state.executableSha256)),"The reinstalled executable differs from the preserved worlds. Those saves were kept; use a new folder for this build.");
  if(!String.Equals(own,Image,StringComparison.OrdinalIgnoreCase)) KeepPackageFile(Image,own);
  // Retain the verified package for repair/reinstall; none of these are saves.
  if(!String.Equals(PackageRoot,root,StringComparison.OrdinalIgnoreCase)) {
   Directory.CreateDirectory(Path.Combine(root,"payload")); KeepPackageFile(Path.Combine(PackageRoot,"package.json"),Path.Combine(root,"package.json"));
   foreach(var file in package.files) KeepPackageFile(Path.Combine(PackageRoot,"payload",file.name),Path.Combine(root,"payload",file.name));
  }
  ReplaceState(root,state); return state;
  } catch { if(Directory.Exists(root)&&!File.Exists(StatePath(root))) { try { WriteNew(Path.Combine(root,"incomplete-installation.json"),Json.Serialize(state)); } catch {} } throw; }
 }
 // Only replace the launcher and the two mod files, including their cached
 // copies. The prepared executable, game data, profiles and bindings stay put.
 // A fixed-order list of hashes lets the same package finish after a power
 // loss. Neither the journal nor the package can supply a destination path.
 static void Update(string root) {
  Need(!String.Equals(root,PackageRoot,StringComparison.OrdinalIgnoreCase)&&!Under(PackageRoot,root)&&!Under(root,PackageRoot),
       "Extract the new package outside the installation and run it from there.");
  var state=State(root); Idle(root);
  var incoming=Payload(PackageRoot);
  Need(incoming.files.Count==5,"This package needs a different update layout.");
  var marker=PendingUpdate(root);
  var resume=File.Exists(marker);
  var installed=resume?null:Payload(root);
  var exe=Exe(root);
  OrdinaryAncestors(Game(root));
  Need(Hash(exe)==state.executableSha256&&Hash(Path.Combine(Game(root),"data.win"))==state.originalDataSha256,
       "The multiplayer game files changed. The update was stopped.");
  Need(Probe(Path.Combine(PackageRoot,"payload","StonksMultiplayer.dll"),exe)==(state.edition=="Steam"?1:2),
       "This package does not support the installed game build.");
  var files=state.files.ToDictionary(f=>f.path,StringComparer.OrdinalIgnoreCase);
  foreach(var flag in RuntimeFlags) {
   var path="game/"+flag;
   Need(files.ContainsKey(path)&&Hash(Path.Combine(root,Relative(path)))==files[path].sha256,"Missing or modified runtime setting: "+flag);
  }
  OrdinaryAncestors(Path.Combine(root,"payload"));
  foreach(var dependency in new[]{"AurieCore.dll","YYToolkit.dll","AuriePatcher.exe"}) {
   var hash=incoming.files.Single(f=>f.name==dependency).sha256;
   Need(Hash(Path.Combine(root,"payload",dependency))==hash,"This update requires a different mod loader.");
   if(dependency=="AuriePatcher.exe")continue;
   var path="game/mods/"+(dependency=="AurieCore.dll"?"Native/":"Aurie/")+dependency;
   OrdinaryAncestors(Path.GetDirectoryName(Path.Combine(root,Relative(path))));
   Need(files[path].sha256==hash&&Hash(Path.Combine(root,Relative(path)))==hash,"The installed mod loader changed.");
  }
  var targets=new List<string>{"Multistonks.exe"};
  var sources=new List<string>{Image};
  foreach(var name in new[]{"StonksMultiplayer.dll","stonks_multiplayer.meow"}) {
   var path="game/mods/"+(name.EndsWith(".dll")?"Aurie/":"")+name;
   var source=Path.Combine(PackageRoot,"payload",name);
   if(!resume) {
    var old=installed.files.Single(f=>f.name==name).sha256;
    Need(files[path].sha256==old&&Hash(Path.Combine(root,Relative(path)))==old,"A local mod file changed. It was kept: "+name);
   }
   files[path].sha256=incoming.files.Single(f=>f.name==name).sha256;
   targets.Add(path); sources.Add(source);
   targets.Add("payload/"+name); sources.Add(source);
  }
  targets.Add("package.json"); sources.Add(Path.Combine(PackageRoot,"package.json"));
  targets.Add("installation.json");
  var destinations=targets.Select(t=>Path.Combine(root,Relative(t))).ToArray();
  var current=destinations.Select(Hash).ToArray();
  Need(System.Reflection.AssemblyName.GetAssemblyName(destinations[0]).Name=="Multistonks","The installed launcher is unrecognized.");
  var metadata=Json.Serialize(state);
  var desired=sources.Select(Hash).ToList();
  using(var sha=SHA256.Create())desired.Add(Hex(sha.ComputeHash(Utf8.GetBytes(metadata))));
  if(!resume) {
   var temp=marker+"."+Guid.NewGuid().ToString("N");
   WriteNew(temp,Json.Serialize(new[]{current,desired.ToArray()}));
   File.Move(temp,marker);
  }
  var hashes=Read<string[][]>(marker);
  Need(hashes.Length==2&&hashes[0].Length==targets.Count&&desired.SequenceEqual(hashes[1]),
       "Finish the interrupted update using the same extracted package.");
  for(int i=0;i<current.Length;i++)
   Need(current[i]==hashes[0][i]||current[i]==desired[i],"A file changed during update: "+targets[i]);
  using(var guard=File.Open(marker,FileMode.Open,FileAccess.Read,FileShare.None)) {
   Idle(root);
   for(int i=0;i<current.Length;i++) {
    if(current[i]==desired[i])continue;
    var target=destinations[i];
    var staged=target+"."+Guid.NewGuid().ToString("N")+".tmp";
    if(i==sources.Count)WriteNew(staged,metadata); else File.Copy(sources[i],staged,false);
    try {
     Need(Hash(staged)==desired[i]&&Hash(target)==current[i],"A file changed during update: "+targets[i]);
     File.Replace(staged,target,null);
    } finally { if(File.Exists(staged))File.Delete(staged); }
   }
   Need(destinations.Select(Hash).SequenceEqual(desired),"Updated files could not be verified.");
   Payload(root);
  }
  File.Delete(marker);
 }
 public static WorldSave NewWorld(string root,string name) {
  RequireComplete(root);
  var state=State(root); Need(state.worlds.Count<128,"The world list is full."); name=(name??"").Trim(); Need(name.Length>0&&name.Length<=64&&!name.Any(Char.IsControl),"Enter a world label of 1–64 characters.");
  var world=new WorldSave {id=Guid.NewGuid().ToString("N").Substring(0,16),name=name}; var profile=Path.Combine(root,"p","c-"+world.id); Need(!Directory.Exists(profile),"World folder already exists.");
  Need((profile+"\\l").Length<=150,"World save path is too long."); Need(Hash(Exe(root))==state.executableSha256,"The installed game changed.");
  foreach(var part in new[]{"l/STONKS_9800","r","host-day-history"}) Directory.CreateDirectory(Path.Combine(profile,part.Replace('/',Path.DirectorySeparatorChar)));
  // Show absolute prices across date ranges. The game's % toggle still saves
  // the player's preference, so seed this only when creating the profile.
  WriteNew(Path.Combine(profile,"l","STONKS_9800","settings.ini"),"[global]\r\nfullscreen=\"0.000000\"\r\nsizescreen=\"2.000000\"\r\nwindow_custom_w=\"1280.000000\"\r\nwindow_custom_h=\"720.000000\"\r\nnotfirstintro=\"1.000000\"\r\nchart_pct=\"0.000000\"\r\n");
  var nonce=new byte[16]; using(var rng=RandomNumberGenerator.Create()) rng.GetBytes(nonce);
  var metadata=new Dictionary<string,object> {{"schema",1},{"edition",state.edition=="Steam"?1:2},{"executable",Exe(root)},{"executableSha256",state.executableSha256},{"localAppData",Path.Combine(profile,"l")},{"appData",Path.Combine(profile,"r")},{"nonce",Hex(nonce)}};
  WriteNew(Path.Combine(profile,"mp-profile.json"),Json.Serialize(metadata)); state.worlds.Add(world); state.selectedProfile=world.id; ReplaceState(root,state); return world;
 }
 public static int Launch(string root,string id,Action<int> started) {
  RequireComplete(root);
  var state=State(root); var world=state.worlds.SingleOrDefault(w=>w.id==id); Need(world!=null,"Choose an existing world."); Need(Hash(Exe(root))==state.executableSha256,"The installed game changed.");
  var profile=Path.Combine(root,"p","c-"+world.id); OrdinaryAncestors(profile); var metadata=Read<Dictionary<string,object>>(Path.Combine(profile,"mp-profile.json"));
  Need((string)metadata["executable"]==Exe(root)&&(string)metadata["executableSha256"]==state.executableSha256&&(string)metadata["localAppData"]==Path.Combine(profile,"l")&&(string)metadata["appData"]==Path.Combine(profile,"r"),"World save metadata does not match this installation.");
  // Only remember an existing, validated profile. The preference is never a path.
  if(state.selectedProfile!=world.id){state.selectedProfile=world.id; ReplaceState(root,state);}
  var start=new ProcessStartInfo(Exe(root),"-inawindow") {UseShellExecute=false,WorkingDirectory=Game(root),CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true};
  start.EnvironmentVariables["LOCALAPPDATA"]=Path.Combine(profile,"l"); start.EnvironmentVariables["APPDATA"]=Path.Combine(profile,"r"); start.EnvironmentVariables.Remove("STONKS_DEV_TEST_NAMESPACE");
  if(state.edition=="Steam") { start.EnvironmentVariables["SteamAppId"]="1539140"; start.EnvironmentVariables["SteamGameId"]="1539140"; }
  using(var process=Process.Start(start)) {
   // Drain immediately and stay alive. A pipe that nobody drains can block the
   // native game's synchronous output during character creation/loading.
   var stdout=process.StandardOutput.BaseStream.CopyToAsync(Stream.Null); var stderr=process.StandardError.BaseStream.CopyToAsync(Stream.Null); started(process.Id); process.WaitForExit(); Task.WaitAll(stdout,stderr); return process.ExitCode;
  }
 }
 public static void Uninstall(string root) {
  RequireComplete(root);
  var metadata=File.Exists(StatePath(root))?StatePath(root):Path.Combine(root,"incomplete-installation.json"); var state=State(root,metadata); Idle(root); ForgetAccess(root); foreach(var entry in state.files) {
   var file=Path.Combine(root,Relative(entry.path)); Need(Under(file,root),"Uninstall path escaped its folder."); OrdinaryAncestors(Path.GetDirectoryName(file));
   if(File.Exists(file)&&Hash(file)==entry.sha256) File.Delete(file);
  }
  // Only exact recorded program/assets were removed. Profile saves, network
  // identities, recovery archives, modified files and unknown files stay put.
  File.Move(metadata,Path.Combine(root,"uninstalled-"+DateTime.UtcNow.ToString("yyyyMMddTHHmmssfffffff")+".json"));
 }
 static Dictionary<string,string> Arguments(string[] args) { var result=new Dictionary<string,string>(); for(int i=0;i<args.Length;i++) { Need(args[i].StartsWith("--")&&!result.ContainsKey(args[i]),"Invalid command arguments."); var key=args[i]; result[key]=(i+1<args.Length&&!args[i+1].StartsWith("--"))?args[++i]:""; } return result; }
 static void Result(Dictionary<string,string> args,object value) { if(args.ContainsKey("--result")) WriteNew(Path.GetFullPath(args["--result"]),Json.Serialize(value)); }
 [STAThread] public static int Main(string[] argv) {
  Dictionary<string,string> args=null; try {
   args=Arguments(argv); var root=Full(args.ContainsKey("--root")?args["--root"]:(File.Exists(StatePath(PackageRoot))?PackageRoot:Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"MultiStonks-01105")));
   if(args.ContainsKey("--install")) { var state=Install(args["--game"],root,args["--edition"]); Result(args,new {ok=true,root=root,edition=state.edition,originalsUnchanged=true}); return 0; }
   if(args.ContainsKey("--apply-auto")) { ApplyAutomatic(root,args); return 0; }
   if(args.ContainsKey("--update")) { Update(root); Result(args,new {ok=true,savesPreserved=true}); return 0; }
   if(args.ContainsKey("--uninstall")) { Uninstall(root); Result(args,new {ok=true,savesPreserved=true}); return 0; }
   if(args.ContainsKey("--new-world")) { var world=NewWorld(root,args["--new-world"]); Result(args,new {ok=true,id=world.id,name=world.name}); return 0; }
   if(args.ContainsKey("--launch-world")) return Launch(root,args["--launch-world"],pid=>Result(args,new {ok=true,pid=pid}));
   Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false); Application.Run(new Launcher(root)); return 0;
  } catch(Exception error) {
   if(args!=null&&args.ContainsKey("--result")) { try { Result(args,new {ok=false,error=error.Message}); } catch {} } else MessageBox.Show(error.Message,"Multistonks",MessageBoxButtons.OK,MessageBoxIcon.Error); return 1;
  }
 }
 // Only interactive setup touches the desktop. Never replace another shortcut.
 static void DesktopLink(string root,bool remove) {
  var desktop=Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
  Need(!String.IsNullOrEmpty(desktop)&&Directory.Exists(desktop),"Desktop folder unavailable.");
  var file=Path.Combine(desktop,"MultiStonks.lnk");
  var target=Path.Combine(root,"Multistonks.exe");
  if(remove&&!File.Exists(file))return;
  var shell=Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell",true));
  object shortcut=null;
  try {
   shortcut=shell.GetType().InvokeMember("CreateShortcut",System.Reflection.BindingFlags.InvokeMethod,null,shell,new object[]{file});
   var type=shortcut.GetType();
   if(File.Exists(file)){
    Need((File.GetAttributes(file)&FileAttributes.ReparsePoint)==0,"Existing desktop link left unchanged.");
    Func<string,string> get=k=>(string)type.InvokeMember(k,System.Reflection.BindingFlags.GetProperty,null,shortcut,null);
    Need(String.Equals(get("TargetPath"),target,StringComparison.OrdinalIgnoreCase)&&String.IsNullOrEmpty(get("Arguments")),"Existing desktop shortcut points elsewhere and was left unchanged.");
    if(remove)File.Delete(file);
    return;
   }
   if(remove)return;
   Action<string,string> set=(k,v)=>type.InvokeMember(k,System.Reflection.BindingFlags.SetProperty,null,shortcut,new object[]{v});
   set("TargetPath",target);set("WorkingDirectory",root);set("Description","MultiStonks multiplayer launcher");
   type.InvokeMember("Save",System.Reflection.BindingFlags.InvokeMethod,null,shortcut,null);
  } finally {if(shortcut!=null)Marshal.FinalReleaseComObject(shortcut);Marshal.FinalReleaseComObject(shell);}
 }
 public sealed partial class Launcher : Form {
  void FinishSetup(string title) {
   UseWaitCursor=false;
   using(var prompt=new Form {Text=title,ClientSize=new System.Drawing.Size(510,192),StartPosition=FormStartPosition.CenterParent,FormBorderStyle=FormBorderStyle.FixedDialog,MinimizeBox=false,MaximizeBox=false}){
    var link=new CheckBox {Text="Create desktop shortcut",Left=20,Top=67,Width=440};
    var play=new CheckBox {Text="Launch MultiStonks",Left=20,Top=97,Width=440};
    var finish=new Button {Text="Finish",Left=369,Top=143,Width=120,Height=30,DialogResult=DialogResult.OK};
    prompt.Controls.Add(new Label {Text=title+"\n"+root,Left=20,Top=12,Width=470,Height=50});
    prompt.Controls.Add(link);prompt.Controls.Add(play);prompt.Controls.Add(finish);prompt.AcceptButton=finish;
    if(prompt.ShowDialog(this)==DialogResult.OK){
     if(link.Checked)try{DesktopLink(root,false);}catch(Exception e){MessageBox.Show(this,e.Message,"Shortcut unavailable");}
     if(play.Checked)try{Process.Start(new ProcessStartInfo(Path.Combine(root,"Multistonks.exe")){WorkingDirectory=root,UseShellExecute=true});}catch(Exception e){MessageBox.Show(this,e.Message,"Launch failed");}
    }
   }
   Close();
  }
  readonly string root; readonly ComboBox worlds=new ComboBox { DropDownStyle=ComboBoxStyle.DropDownList }; readonly TextBox source=new TextBox(); readonly ComboBox edition=new ComboBox(); readonly Label status=new Label();
  Button ButtonAt(string text,int x,int y,int width,Action action) { var button=new Button {Text=text,Left=x,Top=y,Width=width,Height=32}; button.Click+=(s,e)=>{try {action();}catch(Exception error){MessageBox.Show(this,error.Message,"Multistonks",MessageBoxButtons.OK,MessageBoxIcon.Error);}}; Controls.Add(button); return button; }
  public Launcher(string root) {
   this.root=root; Text="Multistonks — friend-test build"; ClientSize=new System.Drawing.Size(610,355); StartPosition=FormStartPosition.CenterScreen; FormBorderStyle=FormBorderStyle.FixedDialog; MaximizeBox=false;
   Controls.Add(new Label {Text="Multistonks",Left=18,Top=16,Width=560,Height=35,Font=new System.Drawing.Font("Segoe UI",16)});
   if(!File.Exists(StatePath(root))) {
    Controls.Add(new Label {Text="Choose your installed STONKS-9800. Setup creates a separate 0.11.0.5 multiplayer copy.",Left=18,Top=62,Width=575,Height=35}); edition.Items.AddRange(new object[]{"Steam","GOG"}); edition.SelectedIndex=0; edition.DropDownStyle=ComboBoxStyle.DropDownList; edition.SetBounds(18,110,100,28); Controls.Add(edition);
    source.SetBounds(18,153,475,28); source.Text=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),"Steam","steamapps","common","STONKS-9800"); Controls.Add(source);
    ButtonAt("Browse…",500,150,90,()=>{using(var picker=new FolderBrowserDialog()) if(picker.ShowDialog(this)==DialogResult.OK) source.Text=picker.SelectedPath;});
    Controls.Add(new Label {Text="Steam 0.11.0.5 / GOG 0.11.0.5\nYour original installation and singleplayer saves stay untouched.",Left=18,Top=200,Width=570,Height=55});
    ButtonAt("Install multiplayer",18,270,180,()=>{UseWaitCursor=true;try {Install(source.Text,root,(string)edition.SelectedItem);FinishSetup("MultiStonks installed");}finally{UseWaitCursor=false;}});
   } else if(!String.Equals(root,PackageRoot,StringComparison.OrdinalIgnoreCase)) {
    var version=Payload(PackageRoot).version;
    Controls.Add(new Label {Text="Update your existing multiplayer installation to "+version+"?\n\n"+root+"\n\nClose all game windows and the installed launcher first. Your multiplayer profiles, save files and game settings will stay in place.",Left=18,Top=66,Width=570,Height=165});
    ButtonAt("Update multiplayer",18,255,180,()=>{UseWaitCursor=true;try {App.Update(root);FinishSetup("MultiStonks updated");}finally{UseWaitCursor=false;}});
   } else {
    RequireComplete(root);
    Controls.Add(new Label {Text="Press Play, then choose Multiplayer in STONKS. Singleplayer saves stay separate.",Left=18,Top=62,Width=570,Height=35}); worlds.SetBounds(18,146,407,28); Controls.Add(worlds); RefreshWorlds();
    Controls.Add(new Label {Text="Multiplayer profile",Left=18,Top=119,Width=475,Height=23});
    Controls.Add(new Label {Text="Use New profile for a new world, even at the same IP and port.\nTo return to a character, choose its profile and use Load Game.",Left=18,Top=184,Width=575,Height=58});
    ButtonAt("New profile…",438,142,150,()=>{using(var prompt=new Form {Text="New multiplayer save profile",ClientSize=new System.Drawing.Size(370,110),StartPosition=FormStartPosition.CenterParent,FormBorderStyle=FormBorderStyle.FixedDialog}) {var label=new TextBox {Left=12,Top=16,Width=342};var ok=new Button {Text="Create",Left=250,Top=60,Width=104,DialogResult=DialogResult.OK};prompt.Controls.Add(label);prompt.Controls.Add(ok);prompt.AcceptButton=ok;if(prompt.ShowDialog(this)==DialogResult.OK){NewWorld(root,label.Text);RefreshWorlds();}}});
    AcceptButton=ButtonAt("Play",18,255,180,()=>{var state=State(root);var selected=state.worlds.Count==0?NewWorld(root,"Multiplayer"):state.worlds[Math.Max(0,worlds.SelectedIndex)];if(state.worlds.Count==0)RefreshWorlds();Hide();Task.Run(()=>{try{Launch(root,selected.id,pid=>{});}catch(Exception error){BeginInvoke((Action)(()=>MessageBox.Show(this,error.Message,"Multistonks")));}finally{BeginInvoke((Action)(()=>Show()));}});});
    ButtonAt("Singleplayer",211,255,160,()=>{var s=State(root);Process.Start(new ProcessStartInfo(Path.Combine(s.originalDirectory,"STONKS-9800.exe")) {UseShellExecute=true,WorkingDirectory=s.originalDirectory});});
    ButtonAt("Remove mod",418,255,172,()=>{if(MessageBox.Show(this,"Remove the multiplayer game copy? Saves and private connection data will be kept.","Multistonks",MessageBoxButtons.YesNo,MessageBoxIcon.Question)==DialogResult.Yes){Uninstall(root);try{DesktopLink(root,true);}catch(Exception){/* Keep unrecognized or inaccessible shortcuts. */}Close();}});
   }
   status.Text="Private friend-test build • multiplayer save data stays on this PC"; status.SetBounds(18,320,575,24); Controls.Add(status);
   if(File.Exists(StatePath(root))&&String.Equals(root,PackageRoot,StringComparison.OrdinalIgnoreCase)) SetupUpdates();
  }
  void RefreshWorlds() {
   var state=State(root);
   worlds.Items.Clear();
   foreach(var world in state.worlds)worlds.Items.Add(world.name);
   if(worlds.Items.Count==0)worlds.Items.Add("Default (automatic)");
   worlds.SelectedIndex=Math.Max(0,state.worlds.FindIndex(w=>w.id==state.selectedProfile));
  }
 }
}
}
