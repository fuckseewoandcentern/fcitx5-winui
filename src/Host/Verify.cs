using WeaselFluent.Core;

namespace WeaselFluent.Host;

public static class Verify
{
    public static int Run()
    {
        var failures = 0;
        void Check(bool condition, string name)
        {
            Console.WriteLine((condition ? "PASS " : "FAIL ") + name);
            if (!condition) failures++;
        }

        var dict = new DictionaryEngine();
        var temp = Path.Combine(Path.GetTempPath(), "weasel-verify-dict.txt");
        File.WriteAllText(temp, "你好\tnihao\n拟好\tnihao\n中国\tzhongguo\n");
        dict.Load(temp);
        var s1 = dict.ProcessKey(0x4E, true); // n
        Check(s1.IsComposing && s1.Preedit == "n", "compose starts");
        dict.ProcessKey(0x49, true);
        dict.ProcessKey(0x48, true);
        dict.ProcessKey(0x41, true);
        var s2 = dict.ProcessKey(0x4F, true);
        Check(s2.Candidates.Any(c => c.Text == "你好"), "nihao candidate");
        var s3 = dict.ProcessKey(0x20, true);
        Check(s3.CommitText == "你好", "space commits first candidate");

        var cfg = new AppConfig { PageSize = 7, Orientation = "vertical" };
        Check(cfg.PageSize == 7 && cfg.Orientation == "vertical", "config fields");

        var probe = Tsf3Diagnostics.Collect();
        Check(probe.InputServicePresent, "InputService.dll present");
        Check(probe.HasDoesSupportTsf3, "DoesActiveInputProfileSupportTSF3 present");
        Console.WriteLine(probe.Summary);
        return failures == 0 ? 0 : 1;
    }
}
