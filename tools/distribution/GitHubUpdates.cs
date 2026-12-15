using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace Multistonks {
public static partial class App {
 const string Api="https://api.github.com/repos/petervanderhook/multistonks/releases";
 const string PublicKey="<RSAKeyValue><Modulus>8adPM++5T5uLmpxrkm8TFrup3Gne3JSK8d/44VjWGmqJYsY1pyyduC670HOX/TyH2U2bvC9nYMbGSzl2Od1RbXajPfsk1Oli3gJaLbj5oNYn0Nvt8Q4CzIh8UOh6PzbTXJRbRA6SNF1Z35x+xzoJJU+IFiXojX1qIHFbVNypeDlbimdYrtRRYZRewxtXk7ubzZyj9DmATJ3kAdhArZD1vzxJjfsYXRiK9CB/jzhvY0vqF3sVSTwiTyj2X7wJrwQu+iSHtD5UtToixXrp6xQwUuJlTna42d1zitm+OJesaWEPuRK+eQemcO2KOg6WNuDdJj7W45W0Z4IfDF6NiNJ8NeO3QU0L/WqgMc9T/gxCAUxdslDVGiG130tM4G2L8DZYCsgUgVt9dERx4a+Y9l+2engH4ud4dzUFExzZTw6yDBbQJrEYdV3vICbYgvpuoEVNhqStoLYh5+xFedVYnND+kr6BG8SkFasRXitBXsP63NgSCLFys8KBRxklu//7rIJJ</Modulus><Exponent>AQAB</Exponent></RSAKeyValue>";
 const string Prefix="proton-";
 public sealed class Asset { public long id; public string name; }
 public sealed class Release { public bool draft; public string tag_name; public Asset[] assets; }
 static Version ProtonVersion(string tag) {
  Version version;
  if(tag==null||!tag.StartsWith(Prefix,StringComparison.Ordinal)
      ||!Version.TryParse(tag.Substring(Prefix.Length),out version)
      ||version.Major<1||version.Minor<1||version.Build!=-1||tag!=Prefix+version)return null;
  return version;
 }
 static Release NextRelease(Release[] releases,Version current) {
  Need(current!=null,"This installation needs a manual update.");
  return releases.Where(r=>r!=null&&!r.draft)
   .Select(r=>new {release=r,version=ProtonVersion(r.tag_name)})
   .Where(r=>r.version!=null&&r.version>current)
   .OrderByDescending(r=>r.version).Select(r=>r.release).FirstOrDefault();
 }
 static byte[] ReadBounded(Stream input,int limit) {
  using(var output=new MemoryStream()){
   byte[] buf=new byte[32768]; int count;
   while((count=input.Read(buf,0,buf.Length))>0){
    Need(output.Length+count<=limit,"Update exceeds size limit.");
    output.Write(buf,0,count);
   }
   return output.ToArray();
  }
 }
 static byte[] Fetch(string token,long id,int limit) {
  var url=new Uri(id==0?Api+"?per_page=20":Api+"/assets/"+id);
  ServicePointManager.SecurityProtocol|=SecurityProtocolType.Tls12;
  for(int hop=0;hop<3;hop++){
   var req=(HttpWebRequest)WebRequest.Create(url);
   req.UserAgent="MultiStonks-Updater";
   req.Accept=id==0?"application/vnd.github+json":"application/octet-stream";
   req.AllowAutoRedirect=false;req.Timeout=12000;req.ReadWriteTimeout=15000;
   if(hop==0&&!String.IsNullOrEmpty(token))req.Headers[HttpRequestHeader.Authorization]="Bearer "+token;
   using(var response=(HttpWebResponse)req.GetResponse()){
    if(response.StatusCode==HttpStatusCode.OK){
     using(var stream=response.GetResponseStream())return ReadBounded(stream,limit);
    }
    Need(id>0&&(int)response.StatusCode==302,"Unexpected download response.");
    url=new Uri(response.Headers["Location"]);
    Need(url.Scheme=="https"&&url.IsDefaultPort&&url.UserInfo==""&&
     (url.Host=="release-assets.githubusercontent.com"||url.Host=="objects.githubusercontent.com"),"Unexpected download site.");
   }
  }
  throw new InvalidDataException();
 }
 static readonly string[] PackageNames={
  "Multistonks.sh","README.md","Multistonks.exe","package.json","SOURCE.txt","licenses/Aurie-YYToolkit-AGPL-3.0.txt",
  "licenses/MbedTLS.txt","payload/AurieCore.dll","payload/AuriePatcher.exe","payload/YYToolkit.dll",
  "payload/StonksMultiplayer.dll","payload/stonks_multiplayer.meow"
 };
 static string Cache { get {return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"MultiStonks-Updater");} }
 static string Stage(byte[] zip,byte[] signature,string tag){
  Need(ProtonVersion(tag)!=null,"Unexpected Proton release.");
  using(var rsa=new RSACryptoServiceProvider(new CspParameters(24))){
   rsa.PersistKeyInCsp=false;rsa.FromXmlString(PublicKey);
   Need(rsa.VerifyData(zip,CryptoConfig.MapNameToOID("SHA256"),signature),"Invalid package signature.");
  }
  var folder=Path.Combine(Cache,Guid.NewGuid().ToString("N"));
  OrdinaryAncestors(folder);
  var expected=new HashSet<string>(PackageNames,StringComparer.Ordinal);
  using(var archive=new ZipArchive(new MemoryStream(zip),ZipArchiveMode.Read)){
   int remaining=32*1024*1024;
   foreach(var entry in archive.Entries){
    Need(expected.Remove(entry.FullName),"Unexpected package entry.");
    var file=Path.Combine(folder,entry.FullName);
    Directory.CreateDirectory(Path.GetDirectoryName(file));OrdinaryAncestors(Path.GetDirectoryName(file));
    using(var stream=entry.Open()){
     var bytes=ReadBounded(stream,remaining);remaining-=bytes.Length;
     using(var dest=File.Open(file,FileMode.CreateNew,FileAccess.Write,FileShare.None))dest.Write(bytes,0,bytes.Length);
    }
   }
   Need(expected.Count==0&&Payload(folder).version==tag,"Incorrect package version.");
  }
  return folder;
 }
 sealed class PrivateAccessRequired : Exception {}
 static string CheckRelease(string token,Version current,Action authenticated) {
  Need(current!=null,"Local builds need manual updates.");
  var releases=Json.Deserialize<Release[]>(Utf8.GetString(Fetch(token,0,1048576)));
  // Cache only after GitHub accepts this login. A later asset download
  // failure should not force the player to re-enter a valid token.
  if(String.IsNullOrEmpty(token)){
   if(!releases.Any(r=>r!=null&&!r.draft&&ProtonVersion(r.tag_name)!=null))throw new PrivateAccessRequired();
  }else if(authenticated!=null)authenticated();
  var next=NextRelease(releases,current);
  if(next==null)return null;
  var name="MultiStonks-Proton-"+ProtonVersion(next.tag_name)+".zip";
  long zip=next.assets.Single(a=>a.name==name).id;
  long sig=next.assets.Single(a=>a.name==name+".sig").id;
  Need(zip>0&&sig>0,"Invalid release.");
  return Stage(Fetch(token,zip,16*1024*1024),Fetch(token,sig,512),next.tag_name);
 }
 static void ApplyAutomatic(string root,Dictionary<string,string> args) {
  int pid=Int32.Parse(args["--apply-auto"]);
  Process parent=null;
  try {parent=Process.GetProcessById(pid);}catch(ArgumentException){}
  if(parent!=null)using(parent)Need(parent.WaitForExit(15000),"Please close the installed launcher.");
  var installedVersion=ProtonVersion(Payload(root).version);
  var incoming=ProtonVersion(Payload(PackageRoot).version);
  Need(installedVersion!=null&&incoming!=null&&incoming>installedVersion,"Expected a newer Proton release.");
  Update(root);
  var installed=Path.Combine(root,"Multistonks.exe");
  Need(Hash(installed)==Hash(Image),"Launcher verification failed.");
  if(args.ContainsKey("--result"))Result(args,new {ok=true,version=Payload(root).version});
  else Process.Start(new ProcessStartInfo(installed){WorkingDirectory=root,UseShellExecute=false});
 }
 static string AccessPath(string root){return Path.Combine(root,"github-updates.dpapi");}
 static void ForgetAccess(string root) {
  string file=AccessPath(root);
  if(File.Exists(file)){OrdinaryFile(file);File.Delete(file);}
 }
 static void SaveAccess(string root,string token){
  var data=ProtectedData.Protect(Utf8.GetBytes(token),null,DataProtectionScope.CurrentUser);
  var file=AccessPath(root); var temp=file+"."+Guid.NewGuid().ToString("N");
  using(var output=File.Open(temp,FileMode.CreateNew))output.Write(data,0,data.Length);
  if(File.Exists(file)){OrdinaryFile(file);File.Replace(temp,file,null);}else File.Move(temp,file);
 }
 static string LoadAccess(string root) {
  var file=AccessPath(root);OrdinaryFile(file);
  Need(new FileInfo(file).Length<8192,"Invalid update settings.");
  return Utf8.GetString(ProtectedData.Unprotect(File.ReadAllBytes(file),null,DataProtectionScope.CurrentUser));
 }
 public sealed partial class Launcher {
  Version build;
  void SetupUpdates(){
   build=ProtonVersion(Read<Package>(Path.Combine(root,"package.json")).version);
   Text="MultiStonks • Proton "+build;
   status.Text="Proton "+build;
   status.SetBounds(18,246,395,32);
   var check=ButtonAt("Check for updates",426,238,164,()=>CheckUpdates(null,true));
   var menu=new ContextMenuStrip();
   menu.Items.Add("Forget GitHub token",null,(s,e)=>{
    try{ForgetAccess(root);status.Text="Proton "+build;}
    catch(Exception){status.Text="Could not remove update settings";}
   });
   menu.Opening+=(s,e)=>e.Cancel=!File.Exists(AccessPath(root));
   check.ContextMenuStrip=menu;
   if(File.Exists(AccessPath(root)))Shown+=(s,e)=>CheckUpdates(null,false);
  }
  void ConfigureUpdates(){
   using(var form=new Form {Icon=Icon,Text="Check for updates",ClientSize=new System.Drawing.Size(410,146),StartPosition=FormStartPosition.CenterParent,FormBorderStyle=FormBorderStyle.FixedDialog,MaximizeBox=false,MinimizeBox=false}){
    var prompt=new Label {Left=16,Top=16,Width=378,Height=24,Text="Enter your GitHub token for private Proton updates."};
    var field=new TextBox {Left=16,Top=46,Width=378,MaxLength=300,UseSystemPasswordChar=true};
    var cancel=new Button {Left=124,Top=96,Width=104,Height=32,Text="Cancel",DialogResult=DialogResult.Cancel};
    var save=new Button {Left=236,Top=96,Width=158,Height=32,Text="Check for updates",DialogResult=DialogResult.OK,Enabled=false};
    field.TextChanged+=(s,e)=>save.Enabled=!String.IsNullOrWhiteSpace(field.Text);
    form.Controls.AddRange(new Control[]{prompt,field,cancel,save});form.AcceptButton=save;form.CancelButton=cancel;
    if(form.ShowDialog(this)!=DialogResult.OK)return;
    var value=field.Text.Trim();field.Clear();
    if(!value.StartsWith("github_pat_",StringComparison.Ordinal)||value.Any(Char.IsControl)){
     status.Text="Enter a fine-grained GitHub token.";return;
    }
    CheckUpdates(value,true);
   }
  }
  async void CheckUpdates(string supplied,bool manual){
   bool prompt=false;
   try{
    Enabled=false;UseWaitCursor=true;status.Text="Checking for updates…";
    Idle(root);
    Action cache=null;
    if(supplied!=null)cache=()=>SaveAccess(root,supplied);
    string token=supplied;
    if(token==null&&File.Exists(AccessPath(root))){
     try{token=LoadAccess(root);}
     catch(CryptographicException){throw new PrivateAccessRequired();}
    }
    string folder=await Task.Run(()=>CheckRelease(token,build,cache));
    if(IsDisposed)return;
    if(folder==null){status.Text="Proton "+build+" • Up to date";return;}
    Idle(root);
    var args="--apply-auto "+Process.GetCurrentProcess().Id+" --root \""+root+"\"";
    Process.Start(new ProcessStartInfo(Path.Combine(folder,"Multistonks.exe"),args){WorkingDirectory=folder,UseShellExecute=false});
    Close();
   }catch(PrivateAccessRequired){
    prompt=manual;
    status.Text=manual?"Proton "+build:"Check for updates to refresh access";
   }catch(CryptographicException){
    status.Text="Update check failed • Check token or signature";
   }catch(WebException error){
    using(var response=error.Response as HttpWebResponse){
     if(manual&&supplied==null&&response!=null&&(response.StatusCode==HttpStatusCode.NotFound||response.StatusCode==HttpStatusCode.Unauthorized)){
      prompt=true;status.Text="Proton "+build;
     }else status.Text=response==null?"Offline • Update check skipped":"GitHub "+(int)response.StatusCode+" • Check repository access";
    }
   }catch(Exception){
    status.Text="Update skipped • Check game, package or settings";
   }finally{if(!IsDisposed){UseWaitCursor=false;Enabled=true;}}
   if(prompt&&!IsDisposed)ConfigureUpdates();
  }
 }
}
}
