// Windows-only installer/launcher. Game assets are copied from the user's own
// supported installation. Save export copies opaque files only on request.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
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
public sealed class WorldSave { public string id; public string name; public string game; }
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
 static string ProfilePath(string root,WorldSave world) {return Path.Combine(root,"p","c-"+world.id);}
 // Serialize profile changes across launcher windows, including game startup.
 static FileStream ProfileGuard(string root){
  RequireComplete(root);
  OrdinaryAncestors(root);
  try{return new FileStream(Path.Combine(root,"profiles.lock"),FileMode.CreateNew,FileAccess.Write,FileShare.None,1,FileOptions.DeleteOnClose);}
  catch(IOException){throw new InvalidOperationException("Another launcher is changing profiles. Try again in a moment.");}
 }
 public static WorldSave NewWorld(string root,string name,string game=null) {
  using(ProfileGuard(root))return CreateProfile(root,name,game);
 }
 static WorldSave CreateProfile(string root,string name,string game) {
  var state=State(root); Need(state.worlds.Count<128,"The multiplayer save list is full."); name=(name??"").Trim(); Need(name.Length>0&&name.Length<=64&&!name.Any(Char.IsControl),"Enter a username of 1–64 characters.");
  var world=new WorldSave {id=Guid.NewGuid().ToString("N").Substring(0,16),name=name,game=game}; var profile=ProfilePath(root,world); OrdinaryAncestors(profile); Need(!Directory.Exists(profile),"World folder already exists.");
  Need((profile+"\\l").Length<=150,"World save path is too long."); Need(Hash(Exe(root))==state.executableSha256,"The installed game changed.");
  foreach(var part in new[]{"l/STONKS_9800","r","host-day-history"}) Directory.CreateDirectory(Path.Combine(profile,part.Replace('/',Path.DirectorySeparatorChar)));
  // Show absolute prices across date ranges. The game's % toggle still saves
  // the player's preference, so seed this only when creating the profile.
  WriteNew(Path.Combine(profile,"l","STONKS_9800","settings.ini"),"[global]\r\nvol_music=\"0.200000\"\r\nvol_sound=\"0.500000\"\r\nfullscreen=\"0.000000\"\r\nsizescreen=\"2.000000\"\r\nwindow_custom_w=\"1280.000000\"\r\nwindow_custom_h=\"720.000000\"\r\nnotfirstintro=\"1.000000\"\r\nchart_pct=\"0.000000\"\r\n");
  var nonce=new byte[16]; using(var rng=RandomNumberGenerator.Create()) rng.GetBytes(nonce);
  var metadata=new Dictionary<string,object> {{"schema",1},{"edition",state.edition=="Steam"?1:2},{"executable",Exe(root)},{"executableSha256",state.executableSha256},{"localAppData",Path.Combine(profile,"l")},{"appData",Path.Combine(profile,"r")},{"nonce",Hex(nonce)}};
  WriteNew(Path.Combine(profile,"mp-profile.json"),Json.Serialize(metadata)); state.worlds.Add(world); state.selectedProfile=world.id; ReplaceState(root,state); return world;
 }
 // A running game cannot replace its save directory. A new host request
 // from the title screen can restart once, after the old process has exited.
 const int HostRequestLimit=2048;
 public static int Launch(string root,string id,Action<int> started) {
  string channel=@"Local\MultiStonks.Host."+Guid.NewGuid().ToString("N");
  using(var memory=MemoryMappedFile.CreateNew(channel,4+HostRequestLimit))
  using(var view=memory.CreateViewAccessor()) {
   int result=RunGame(root,id,started,channel);
   int length=view.ReadInt32(0);
   if(length==0||result!=0)return result;
   Need(length>0&&length<=HostRequestLimit,"Invalid host settings.");
   var bytes=new byte[length];
   view.ReadArray(4,bytes,0,length);
   var request=Json.Deserialize<Dictionary<string,object>>(new UTF8Encoding(false,true).GetString(bytes));
   var game=request["gameName"] as string;
   Need(!String.IsNullOrWhiteSpace(game)&&game.Length<=96&&!game.Any(Char.IsControl),"Invalid game name.");
   var previous=State(root).worlds.Single(w=>w.id==id);
   var fresh=NewWorld(root,previous.name,game);
   // Negative length marks the return trip. Never retry a failed startup.
   view.Write(0,-length);
   return RunGame(root,fresh.id,pid=>{},channel);
  }
 }
 static string CheckedProfile(string root,InstallState state,WorldSave world) {
  var profile=ProfilePath(root,world); OrdinaryAncestors(profile); var metadata=Read<Dictionary<string,object>>(Path.Combine(profile,"mp-profile.json"));
  Need((string)metadata["executable"]==Exe(root)&&(string)metadata["executableSha256"]==state.executableSha256&&(string)metadata["localAppData"]==Path.Combine(profile,"l")&&(string)metadata["appData"]==Path.Combine(profile,"r"),"World save metadata does not match this installation.");
  return profile;
 }
 static int RunGame(string root,string id,Action<int> started,string channel) {
  using(var guard=ProfileGuard(root)){
   var state=State(root); var world=state.worlds.SingleOrDefault(w=>w.id==id); Need(world!=null,"Choose a multiplayer profile."); Need(Hash(Exe(root))==state.executableSha256,"The installed game changed.");
   var profile=CheckedProfile(root,state,world);
   // Only remember an existing, validated profile. The preference is never a path.
   if(state.selectedProfile!=world.id){state.selectedProfile=world.id; ReplaceState(root,state);}
   var env=new System.Collections.SortedList(Environment.GetEnvironmentVariables(),StringComparer.OrdinalIgnoreCase);
   env["LOCALAPPDATA"]=Path.Combine(profile,"l"); env["APPDATA"]=Path.Combine(profile,"r"); env.Remove("STONKS_DEV_TEST_NAMESPACE");
   env["MULTISTONKS_PROFILE_NAME"]=world.name;
   env["MULTISTONKS_HOST_CHANNEL"]=channel;
   if(state.edition=="Steam") { env["SteamAppId"]="1539140"; env["SteamGameId"]="1539140"; }
   return StartGame(Exe(root),Game(root),env,pid=>{guard.Dispose();started(pid);});
  }
 }

 [StructLayout(LayoutKind.Sequential)]
 struct StartupInfo {
  public int size;
  public IntPtr reserved,desktop,title;
  public int x,y,width,height,columns,rows,fill,flags;
  public short showWindow,reservedSize;
  public IntPtr reservedData,input,output,error;
 }
 [StructLayout(LayoutKind.Sequential)]
 struct ProcessInfo { public IntPtr process,thread; public int pid,tid; }
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
 static extern bool CreateProcessW(string image,StringBuilder command,IntPtr processSecurity,IntPtr threadSecurity,
  bool inheritHandles,uint flags,byte[] environment,string directory,ref StartupInfo startup,out ProcessInfo child);
 [DllImport("kernel32.dll",SetLastError=true)] static extern uint WaitForSingleObject(IntPtr handle,uint timeout);
 [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetExitCodeProcess(IntPtr handle,out int code);
 [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
 static int StartGame(string image,string directory,System.Collections.SortedList env,Action<int> started) {
  // Aurie calls AllocConsole after launch. .NET Framework ignores WindowStyle
  // with UseShellExecute=false, so pass its initial visibility to Windows here.
  const int STARTF_USESHOWWINDOW=1;
  const short SW_HIDE=0;
  const uint CREATE_UNICODE_ENVIRONMENT=0x400;
  var startup=new StartupInfo{size=Marshal.SizeOf(typeof(StartupInfo))};
  if((string)env["MULTISTONKS_DEBUG_CONSOLE"]!="1"){startup.flags=STARTF_USESHOWWINDOW; startup.showWindow=SW_HIDE;}
  var block=new StringBuilder();
  foreach(string key in env.Keys)
   block.Append(key).Append('=').Append(env[key]).Append('\0');
  var bytes=Encoding.Unicode.GetBytes(block.Append('\0').ToString());
  var command=new StringBuilder("\""+image+"\" -inawindow");
  ProcessInfo child;
  if(!CreateProcessW(image,command,IntPtr.Zero,IntPtr.Zero,false,CREATE_UNICODE_ENVIRONMENT,bytes,directory,ref startup,out child))
   throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
  CloseHandle(child.thread);
  try {
   started(child.pid);
   int code;
   if(WaitForSingleObject(child.process,uint.MaxValue)!=0||!GetExitCodeProcess(child.process,out code))
    throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
   return code;
  } finally { CloseHandle(child.process); }
 }
 static string DefaultRoot {get{return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"MultiStonks-01105");}}
 static bool SamePath(string a,string b){return String.Equals(Full(a),Full(b),StringComparison.OrdinalIgnoreCase);}
 // The interactive purge is confined to the dedicated installation and updater
 // directories. Neither a manifest entry nor a command-line root can expand it.
 static void CheckRemovalTree(string path,bool checkFiles=false){
  OrdinaryAncestors(path);
  foreach(var entry in Directory.EnumerateFileSystemEntries(path)){
   var attributes=File.GetAttributes(entry);
   Need((attributes&FileAttributes.ReparsePoint)==0,"Cannot remove a linked item: "+entry);
   if((attributes&FileAttributes.Directory)!=0)CheckRemovalTree(entry,checkFiles);
   else if(checkFiles){
    Need((attributes&FileAttributes.ReadOnly)==0,"Cannot remove a read-only file: "+entry);
    using(File.Open(entry,FileMode.Open,FileAccess.Read,FileShare.None)){}
   }
  }
 }
 static void ClearRemovalTree(string path,string keep){
  OrdinaryAncestors(path);
  foreach(var entry in Directory.GetFileSystemEntries(path)){
   var attributes=File.GetAttributes(entry);
   Need((attributes&FileAttributes.ReparsePoint)==0,"Cannot remove a linked item.");
   if((attributes&FileAttributes.Directory)!=0){
    ClearRemovalTree(entry,null);
    Directory.Delete(entry,false);
   }else if(!String.Equals(entry,keep,StringComparison.OrdinalIgnoreCase)){
    File.Delete(entry);
   }
  }
 }
 static void DeleteProfile(string root,string id){
  using(ProfileGuard(root)){
   Idle(root);
   var state=State(root);
   var world=state.worlds.SingleOrDefault(w=>String.Equals(w.id,id,StringComparison.OrdinalIgnoreCase));
   Need(world!=null&&world.id==id,"The profile list changed. Select a profile again.");
   // Only the selected c- directory belongs to this player. Server worlds
   // and recovery archives are siblings and can be shared by other profiles.
   var profile=ProfilePath(root,world);
   OrdinaryAncestors(profile);
   var original=Full(state.originalDirectory);
   Need(!SamePath(original,profile)&&!Under(original,profile)&&!Under(profile,original),"The profile overlaps the original game.");
   // Keep the row and its ownership metadata until the contents are gone.
   // A retry can finish removing an empty folder or a stale list entry.
   FileAttributes attributes;
   try{attributes=File.GetAttributes(profile);}
   catch(DirectoryNotFoundException){attributes=0;}
   catch(FileNotFoundException){attributes=0;}
   if(attributes!=0){
    Need((attributes&(FileAttributes.Directory|FileAttributes.ReparsePoint))==FileAttributes.Directory,"Invalid profile folder.");
    if(Directory.EnumerateFileSystemEntries(profile).Any()){
     CheckedProfile(root,state,world);
     CheckRemovalTree(profile,true);
     var metadata=Path.Combine(profile,"mp-profile.json");
     ClearRemovalTree(profile,metadata);
     File.Delete(metadata);
    }
    Directory.Delete(profile,false);
   }
   int index=state.worlds.IndexOf(world);
   state.worlds.RemoveAt(index);
   if(!state.worlds.Any(w=>w.id==state.selectedProfile))
    state.selectedProfile=state.worlds.Count==0?null:state.worlds[Math.Min(index,state.worlds.Count-1)].id;
   ReplaceState(root,state);
  }
 }
 static void RemoveInstalledCopy(string root){
  Need(SamePath(root,DefaultRoot)&&SamePath(Image,Path.Combine(root,"Multistonks.exe")),"Open the installed launcher to uninstall.");
  Idle(root);
  var state=State(root);
  string original=Full(state.originalDirectory);
  foreach(var folder in new[]{root,Cache}){
   Need(!SamePath(original,folder)&&!Under(original,folder)&&!Under(folder,original),"The original game folder overlaps the multiplayer installation.");
   if(Directory.Exists(folder))CheckRemovalTree(folder);
  }
  // Keep the signed-in user's other installations and their desktop links.
  if(Directory.Exists(Cache)){ClearRemovalTree(Cache,null);Directory.Delete(Cache,false);}
  ClearRemovalTree(root,Image);
  try{DesktopLink(root,true);}catch(Exception){/* Keep unrelated shortcuts. */}
  // Windows locks the running launcher until exit. A temporary copy can
  // remove only the identical launcher and its already empty folder.
  var temp=Path.GetTempPath();OrdinaryAncestors(temp);
  var helper=Path.Combine(temp,"Multistonks-Uninstall-"+Guid.NewGuid().ToString("N")+".exe");
  File.Copy(Image,helper,false);
  Need(Hash(helper)==Hash(Image),"Uninstaller verification failed.");
  Process.Start(new ProcessStartInfo(helper,"--finish-uninstall "+Process.GetCurrentProcess().Id){WorkingDirectory=temp,UseShellExecute=false});
 }
 static void FinishUninstall(int pid){
  Process parent=null;
  try{parent=Process.GetProcessById(pid);}catch(ArgumentException){}
  if(parent!=null)using(parent)Need(parent.WaitForExit(15000),"Close the launcher to finish uninstalling.");
  var root=DefaultRoot;var launcher=Path.Combine(root,"Multistonks.exe");
  OrdinaryAncestors(root);
  Need(!SamePath(Image,launcher)&&Directory.GetFileSystemEntries(root).Length==1&&Hash(launcher)==Hash(Image),"The installation changed during removal.");
  File.Delete(launcher);
  Directory.Delete(root,false);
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
   args=Arguments(argv);
   if(args.ContainsKey("--finish-uninstall")){FinishUninstall(Int32.Parse(args["--finish-uninstall"]));return 0;}
   var root=Full(args.ContainsKey("--root")?args["--root"]:(File.Exists(StatePath(PackageRoot))?PackageRoot:DefaultRoot));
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
  void ConfirmUninstall(){
   Idle(root);
   bool full=SamePath(root,DefaultRoot);
   var warning=full?"Uninstall Multistonks? This permanently deletes all multiplayer profiles, saves, settings, saved update access and cached updates on this PC for this installation.\n\nYour original game and singleplayer saves stay intact."
                   :"Remove this custom installation's game files? Its multiplayer profiles and saves will be kept.";
   if(MessageBox.Show(this,warning,"Uninstall Multistonks",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
   UseWaitCursor=true;
   try{
    if(full)RemoveInstalledCopy(root);
    else{Uninstall(root);try{DesktopLink(root,true);}catch(Exception){}}
    Close();
   }finally{UseWaitCursor=false;}
  }
  void FinishSetup(string title) {
   UseWaitCursor=false;
   bool first=State(root).worlds.Count==0;
   int offset=first?50:0;
   using(var prompt=new Form {Icon=Icon,Text="Multistonks Setup",ClientSize=new System.Drawing.Size(396,184+offset),StartPosition=FormStartPosition.CenterParent,FormBorderStyle=FormBorderStyle.FixedDialog,MinimizeBox=false,MaximizeBox=false}){
    var name=new TextBox {Left=18,Top=46,Width=358,MaxLength=24};
    var link=new CheckBox {Text="Create desktop shortcut",Left=18,Top=50+offset,Width=358};
    var play=new CheckBox {Text="Launch Multistonks",Left=18,Top=79+offset,Width=358};
    var finish=new Button {Text="Finish",Left=257,Top=129+offset,Width=120,Height=32,Enabled=!first};
    prompt.Controls.Add(new Label {Text=first?"Enter your username.":title,Left=18,Top=18,Width=358});
    if(first){
     prompt.Controls.Add(name);
     name.TextChanged+=(s,e)=>finish.Enabled=ValidUsername(name.Text);
    }
    finish.Click+=(s,e)=>{
     try{
      if(first)NewWorld(root,name.Text);
      prompt.DialogResult=DialogResult.OK;
     }catch(Exception error){MessageBox.Show(prompt,error.Message,"Multistonks Setup",MessageBoxButtons.OK,MessageBoxIcon.Error);}
    };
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
   this.root=root; Icon=System.Drawing.Icon.ExtractAssociatedIcon(Image); Text="MultiStonks"; ClientSize=new System.Drawing.Size(610,355); StartPosition=FormStartPosition.CenterScreen; FormBorderStyle=FormBorderStyle.FixedDialog; MaximizeBox=false;
   bool setup=!File.Exists(StatePath(root));
   if(setup)Text="Multistonks Setup";
   Controls.Add(new Label {Text=setup?"Multistonks Setup":"Multistonks",Left=18,Top=16,Width=560,Height=35,Font=new System.Drawing.Font("Segoe UI",16)});
   if(setup) {
    ClientSize=new System.Drawing.Size(610,259);
    Controls.Add(new Label {Text="Select your version.",Left=18,Top=63,Width=570,Height=20});
    edition.DropDownStyle=ComboBoxStyle.DropDownList;
    edition.Items.AddRange(new object[]{"Steam","GOG"});edition.SetBounds(18,85,172,28);Controls.Add(edition);
    var folders=new[]{
     Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),"Steam","steamapps","common","STONKS-9800"),
     Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),"GOG Galaxy","Games","STONKS-9800 Stock Market Simulator")
    };
    Controls.Add(new Label {Text="Adjust the path to match your STONKS-9800 folder.",Left=18,Top=131,Width=570,Height=20});
    source.SetBounds(18,156,475,28);Controls.Add(source);
    int previous=-1;
    edition.SelectedIndexChanged+=(s,e)=>{
     if(previous>=0)folders[previous]=source.Text;
     previous=edition.SelectedIndex;
     if(previous>=0)source.Text=folders[previous];
    };
    edition.SelectedIndex=0;
    ButtonAt("Browse…",500,151,90,()=>{
     using(var picker=new FolderBrowserDialog()){
      if(Directory.Exists(source.Text))picker.SelectedPath=source.Text;
      if(picker.ShowDialog(this)==DialogResult.OK)source.Text=picker.SelectedPath;
     }
    });
    ButtonAt("Install Multistonks",18,207,172,()=>{
     UseWaitCursor=true;
     try {Install(source.Text,root,(string)edition.SelectedItem);FinishSetup("Multistonks installed");}
     finally{UseWaitCursor=false;}
    });
    return;
   }
   if(!String.Equals(root,PackageRoot,StringComparison.OrdinalIgnoreCase)) {
    var version=Payload(PackageRoot).version;
    Controls.Add(new Label {Text="Update your existing multiplayer installation to "+version+"?\n\n"+root+"\n\nClose all game windows and the installed launcher first. Your multiplayer profiles, save files and game settings will stay in place.",Left=18,Top=66,Width=570,Height=165});
    ButtonAt("Update multiplayer",18,255,180,()=>{UseWaitCursor=true;try {App.Update(root);FinishSetup("MultiStonks updated");}finally{UseWaitCursor=false;}});
   } else {
    RequireComplete(root);
    ClientSize=new System.Drawing.Size(610,293);
    Controls.Add(new Label {Text="Select or create a multiplayer profile and then play with friends through the Multiplayer option in the Main Menu.",Left=18,Top=60,Width=572,Height=39});
    Controls.Add(new Label {Text="Multiplayer profile",Left=18,Top=108,Width=395,Height=22});
    worlds.SetBounds(18,134,300,28); worlds.DropDownWidth=572; Controls.Add(worlds);
    ButtonAt("New profile…",330,130,122,()=>PromptProfile());
    deleteProfile=ButtonAt("Delete profile…",464,130,126,ConfirmDeleteProfile);
    AcceptButton=ButtonAt("Launch",18,182,211,()=>{
     if(worlds.Items.Count==0&&!PromptProfile())return;
     var selected=SelectedProfileId();
     Hide();
     Task.Run(()=>{try{Launch(root,selected,pid=>{});}
      catch(Exception error){BeginInvoke((Action)(()=>MessageBox.Show(this,error.Message,"Multistonks")));}
      finally{BeginInvoke((Action)(()=>{Show();RefreshWorlds();}));}});
    });
    exportSave=ButtonAt("Export save…",241,182,172,()=>ShowSaveExport(this,root,SelectedProfileId()));
    ButtonAt("Uninstall",426,182,164,ConfirmUninstall);
    RefreshWorlds();
    Controls.Add(status);
    SetupUpdates();
   }
  }
  bool PromptProfile(){
   using(var prompt=new Form {Icon=Icon,Text="Multiplayer profile",ClientSize=new System.Drawing.Size(370,144),StartPosition=FormStartPosition.CenterParent,FormBorderStyle=FormBorderStyle.FixedDialog,MaximizeBox=false,MinimizeBox=false}){
    var name=new TextBox {Left=16,Top=44,Width=338,MaxLength=24};
    var cancel=new Button {Text="Cancel",Left=132,Top=94,Width=104,Height=32,DialogResult=DialogResult.Cancel};
    var create=new Button {Text="Create",Left=246,Top=94,Width=108,Height=32,Enabled=false,DialogResult=DialogResult.OK};
    name.TextChanged+=(s,e)=>create.Enabled=ValidUsername(name.Text);
    prompt.Controls.AddRange(new Control[]{new Label {Text="Enter your username.",Left=16,Top=16,Width=338},name,cancel,create});
    prompt.AcceptButton=create;prompt.CancelButton=cancel;
    if(prompt.ShowDialog(this)!=DialogResult.OK)return false;
    NewWorld(root,name.Text);RefreshWorlds();return true;
   }
  }
  static bool ValidUsername(string value){
   string name=value.Trim();
   return name.Length>0&&name.Length<=24&&!name.Any(Char.IsControl)&&!name.Contains("|")&&Encoding.UTF8.GetByteCount(name)<=64;
  }
  Button deleteProfile,exportSave;
  void ConfirmDeleteProfile(){
   var id=SelectedProfileId();
   if(id==null)return;
   string warning="Permanently delete “"+worlds.SelectedItem+"”?\n\nThis removes its local saves, settings, recovery files and player identity. You may lose access to games you joined or hosted.\n\nOther profiles and shared world files will stay on this PC.";
   if(MessageBox.Show(this,warning,"Delete profile",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
   UseWaitCursor=true;
   try{DeleteProfile(root,id);}
   finally{UseWaitCursor=false;RefreshWorlds();}
  }
  string[] profileIds=new string[0];
  string SelectedProfileId(){return worlds.SelectedIndex<0?null:profileIds[worlds.SelectedIndex];}
  void RefreshWorlds() {
   var state=State(root);
   profileIds=state.worlds.Select(w=>w.id).ToArray();
   worlds.Items.Clear();
   var labels=state.worlds.Select(w=>String.IsNullOrEmpty(w.game)?w.name:w.name+" ("+w.game+")").ToArray();
   for(int i=0;i<labels.Length;i++){
    bool duplicate=labels.Count(label=>String.Equals(label,labels[i],StringComparison.OrdinalIgnoreCase))>1;
    worlds.Items.Add(labels[i]+(duplicate?"  ["+profileIds[i]+"]":""));
   }
   deleteProfile.Enabled=exportSave.Enabled=worlds.Items.Count>0;
   if(worlds.Items.Count==0)return;
   worlds.SelectedIndex=Math.Max(0,state.worlds.FindIndex(w=>w.id==state.selectedProfile));
  }
 }
}
}
