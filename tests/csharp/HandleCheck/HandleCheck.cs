// WinForms can recreate the HWND while the form stays alive. Retain the managed wrappers so
// the test observes disposal on the very next event, independently of garbage collection.
using System;
using System.Windows.Forms;

internal sealed partial class EsiaForm
{
    internal bool ResourcesDetached => _painter == null && _list == null && _text == null &&
                                       _textures == null && _renderer == null && _surface == null;

    internal Func<bool> CheckFrame()
    {
        if (!IsHandleCreated || Visible || _painter == null || _list == null || _text == null ||
            _textures == null || _renderer == null || _surface == null)
            throw new InvalidOperationException("Expected all resources on a hidden window.");
        var (painter, list, text, textures, renderer, surface) = (_painter, _list, _text, _textures, _renderer, _surface);
        RenderFrame();
        if (renderer.Stats.DrawCalls == 0)
            throw new InvalidOperationException("No frame submitted to the current surface.");
        return () => painter.Handle == IntPtr.Zero && list.Handle == IntPtr.Zero && text.Handle == IntPtr.Zero &&
                     textures.Handle == IntPtr.Zero && renderer.Handle == IntPtr.Zero && surface.Handle == IntPtr.Zero &&
                     surface.Device.Handle == IntPtr.Zero;
    }
}

internal static class HandleCheck
{
    [STAThread]
    private static void Main()
    {
        Application.SetUnhandledExceptionMode(UnhandledExceptionMode.ThrowException);
        using var form = new EsiaForm(noActivate: true, screenshot: null, screenshotFrame: 0);
        int created = 0, destroyed = 0;
        form.HandleCreated += (_, _) => ++created;
        form.HandleDestroyed += (_, _) =>
        {
            ++destroyed;
            if (!form.ResourcesDetached)
                throw new InvalidOperationException("Resources still attached in HandleDestroyed.");
            form.RenderFrame();   // no-op during teardown, must not recreate the window
        };
        _ = form.Handle;
        var oldReleased = form.CheckFrame();
        form.ShowInTaskbar = false;
        if (created != 2 || destroyed != 1 || !oldReleased())
            throw new InvalidOperationException("The previous HWND's resources survived recreation.");
        var currentReleased = form.CheckFrame();
        form.Close();
        if (!form.IsDisposed || destroyed != 2 || !currentReleased() || !form.ResourcesDetached)
            throw new InvalidOperationException("The last HWND's resources survived Close.");
        Console.WriteLine("Two hidden HWNDs rendered and released their resources on destruction.");
    }
}
