using System.Text.Json;
using System.Text.Json.Serialization;

namespace WeaselFluent.Core;

public sealed class AppConfig
{
    public string Orientation { get; set; } = "horizontal";
    public int PageSize { get; set; } = 5;
    public string ThemeMode { get; set; } = "system";
    public int FontSize { get; set; } = 14;
    public int CornerRadius { get; set; } = 8;
    public bool ShowLabel { get; set; } = true;
    public bool ShowPreedit { get; set; } = true;
    public string Schema { get; set; } = "luna_pinyin";
    public string Backend { get; set; } = "auto";
    public bool EnableTsf3 { get; set; } = true;

    public static string DirectoryPath =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "WeaselFluentWinUI");

    public static string FilePath => Path.Combine(DirectoryPath, "config.json");

    public static AppConfig Load()
    {
        Directory.CreateDirectory(DirectoryPath);
        if (!File.Exists(FilePath))
        {
            var created = new AppConfig();
            created.Save();
            return created;
        }

        try
        {
            var json = File.ReadAllText(FilePath);
            return JsonSerializer.Deserialize<AppConfig>(json, JsonOptions()) ?? new AppConfig();
        }
        catch
        {
            return new AppConfig();
        }
    }

    public void Save()
    {
        Directory.CreateDirectory(DirectoryPath);
        File.WriteAllText(FilePath, JsonSerializer.Serialize(this, JsonOptions()));
    }

    static JsonSerializerOptions JsonOptions() => new()
    {
        WriteIndented = true,
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        DefaultIgnoreCondition = JsonIgnoreCondition.Never,
    };
}
