using System;
using System.Windows.Forms;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;

namespace SiddPSX;

internal static class Program
{
    [STAThread]
    private static void Main()
    {
        ApplicationConfiguration.Initialize();
        Application.Run(new MainWindow());
    }
}

internal sealed class MainWindow : Form
{
    private readonly WebView2 browser = new() { Dock = DockStyle.Fill };

    public MainWindow()
    {
        Text = "SIDD PSX";
        Width = 1180;
        Height = 760;
        MinimumSize = new System.Drawing.Size(760, 520);
        BackColor = System.Drawing.Color.FromArgb(8, 10, 17);
        Controls.Add(browser);
        Shown += StartBrowser;
    }

    private async void StartBrowser(object? sender, EventArgs e)
    {
        try
        {
            await browser.EnsureCoreWebView2Async();
            browser.CoreWebView2.Settings.AreDefaultContextMenusEnabled = true;
            browser.CoreWebView2.Settings.AreDevToolsEnabled = false;
            browser.CoreWebView2.SetVirtualHostNameToFolderMapping(
                "sidd-psx.local",
                AppContext.BaseDirectory,
                CoreWebView2HostResourceAccessKind.Allow);
            browser.Source = new Uri("https://sidd-psx.local/index.html");
        }
        catch (Exception ex)
        {
            MessageBox.Show(
                "SIDD PSX could not start WebView2. Install the Microsoft Edge WebView2 Runtime and .NET 8 Desktop Runtime, then try again.\n\n" + ex.Message,
                "SIDD PSX startup error",
                MessageBoxButtons.OK,
                MessageBoxIcon.Error);
            Close();
        }
    }
}
