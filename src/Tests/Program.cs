using WeaselFluent.Core;
using WeaselFluent.Shared;

int failures = 0;
void Check(bool condition, string name)
{
    Console.WriteLine((condition ? "PASS " : "FAIL ") + name);
    if (!condition) failures++;
}

var dict = new DictionaryEngine();
var path = Path.Combine(Path.GetTempPath(), "weasel-test-dict.txt");
File.WriteAllLines(path, new[] { "你好\tnihao", "拟好\tnihao", "中\tzhong" });
dict.Load(path);
foreach (var ch in "nihao")
    dict.ProcessKey(char.ToUpperInvariant(ch), true);
var state = dict.Snapshot();
Check(state.Candidates.Any(c => c.Text == "你好"), "dictionary lookup");
var commit = dict.ProcessKey(0x20, true);
Check(commit.CommitText == "你好", "commit");

var req = new KeyRequest { Text = "abc", Header = ProtocolIo.NewHeader(IpcCommand.Ping, 0, 1) };
var bytes = ProtocolIo.Serialize(req);
var back = ProtocolIo.Deserialize<KeyRequest>(bytes);
Check(back.Header.Magic == Protocol.Magic, "protocol roundtrip");

var probe = Tsf3Diagnostics.Collect();
Check(probe.Build > 0, "os build");
Check(probe.Summary.Contains("InputService.dll"), "diagnostics summary");
Console.WriteLine(probe.Summary);
return failures == 0 ? 0 : 1;
