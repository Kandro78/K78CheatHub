using System.Windows;
using System.Windows.Media;
using System.Windows.Threading;

namespace TrainerApp;

// Decorative layer behind the controls. Keep the low frame rate independent of the game.
public sealed partial class SeaBackdrop : FrameworkElement
{
    readonly DispatcherTimer timer = new() { Interval = TimeSpan.FromMilliseconds(80) };
    readonly System.Diagnostics.Stopwatch clock = new();
    Window? owner;
    static readonly Geometry[] runes = new[] {
        Geometry.Parse("M-6 7L0 -9L6 7M-5 2L5 2M0 2V10"),
        Geometry.Parse("M0 -10V10M-6 -6L0 0L6 -6M-5 6L0 2L5 6"),
        Geometry.Parse("M0 -9L6 0L0 9L-6 0ZM0 -9V9"),
        Geometry.Parse("M-5 -8V8L5 -2L-5 -6M5 8L0 3")
    };
    static readonly Geometry bolt = Geometry.Parse("M0 0L-27 36L-21 42L-57 75L-42 72L-84 129M-27 36L-45 39L-69 60");
    static readonly Pen runePen = new(Brushes.PaleGoldenrod,1.1);
    static readonly Pen lightning = new(Brushes.LightCyan,1.3);
    static RadialGradientBrush Glow(byte r, byte g, byte b)
    {
        var brush = new RadialGradientBrush(Color.FromRgb(r,g,b),Color.FromArgb(0,r,g,b));
        brush.Freeze();
        return brush;
    }
    static readonly Brush fog = Glow(118,172,150), haze = Glow(153,116,184), motes = Glow(122,252,205), sky = Glow(170,208,255);
    public SeaBackdrop()
    {
        ClipToBounds = true;
        IsHitTestVisible = false;
        timer.Tick += (_,_) => InvalidateVisual();
        IsVisibleChanged += (_,_) => UpdateMotion();
        Loaded += (_,_) =>
        {
            owner = Window.GetWindow(this);
            if (owner != null) owner.StateChanged += StateChanged;
            Themes.Colors.PropertyChanged += StateChanged;
            SystemParameters.StaticPropertyChanged += StateChanged;
            UpdateMotion();
        };
        Unloaded += (_,_) =>
        {
            if (owner != null) owner.StateChanged -= StateChanged;
            Themes.Colors.PropertyChanged -= StateChanged;
            SystemParameters.StaticPropertyChanged -= StateChanged;
            owner = null;
            UpdateMotion();
        };
    }
    void StateChanged(object? sender, EventArgs e) => UpdateMotion();
    void UpdateMotion()
    {
        bool animate = owner != null && IsVisible && owner.WindowState != WindowState.Minimized && Themes.Colors.MotionEnabled;
        timer.IsEnabled = animate;
        if (animate) clock.Start();
        else clock.Stop();
        InvalidateVisual();
    }
    protected override void OnRender(DrawingContext dc)
    {
        double w = ActualWidth, h = ActualHeight, t = clock.Elapsed.TotalSeconds;
        if (w <= 0 || h <= 0) return;
        if (Themes.Active.Motion != "sea")
        {
            DrawAtmosphere(dc,w,h,t);
            return;
        }
        bool banner = h < 150;
        double r = banner ? h*.46 : Math.Min(w*.19,h*.21);
        double cx = banner ? w*.67 : w*.68, cy = banner ? h*.54 : h*.36;
        for(int i=0;i<12;i++)
        {
            double u=(i*.382+t*(i%2==0?.015:.009))%1;
            dc.PushOpacity(.18);
            dc.DrawEllipse(i%2==0?fog:haze,null,new Point(w*(1.6*u-.3),h*(.82+.08*Math.Sin(t*.26+9*i))),w*.23,h*(.12+.05*Math.Cos(t*.2+i)));
            dc.Pop();
        }
        for(int i=0;i<17;i++)
        {
            double a=i*.185-1.48;
            dc.PushOpacity(.21+.09*Math.Sin(t*.65+i*1.7));
            dc.PushTransform(new TranslateTransform(cx+r*Math.Sin(a),cy-r*Math.Cos(a)));
            dc.PushTransform(new RotateTransform(a*180/Math.PI));
            if(banner) dc.PushTransform(new ScaleTransform(.4,.4));
            dc.DrawGeometry(null,runePen,runes[i%4]);
            if(banner) dc.Pop();
            dc.Pop();dc.Pop();dc.Pop();
        }
        for(int i=0;i<(banner?16:56);i++)
        {
            double u=(i*.618+t*(.011+(i%5)*.003))%1, size=2+i%4;
            var pt=new Point(w*(.5+.48*Math.Sin(16*i+.02*t))+8*Math.Sin(t*.4+i),h*(1-u));
            dc.PushOpacity(Math.Sin(u*Math.PI)*(.48+.26*Math.Sin(i+t)));
            dc.DrawEllipse(motes,null,pt,size*1.7,size*1.7);
            dc.DrawEllipse(Brushes.LightGoldenrodYellow,null,pt,size*.28,size*.28);
            dc.Pop();
        }
        double pulse=(t+12)%23;
        if(pulse<1.1 && timer.IsEnabled)
        {
            dc.PushOpacity(.28*Math.Sin(pulse*Math.PI/1.1));
            dc.DrawEllipse(sky,null,new Point(w*.9,0),w*.23,h*.55);
            dc.PushTransform(new TranslateTransform(w*.94,0));
            if(banner) dc.PushTransform(new ScaleTransform(.36,.36));
            dc.DrawGeometry(null,lightning,bolt);
            if(banner) dc.Pop();
            dc.Pop();dc.Pop();
        }
    }
}
