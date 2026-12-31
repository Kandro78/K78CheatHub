using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Shapes;

namespace TrainerApp;

// The group cards' hover light, after the MagicBento reference: a spotlight and an edge glow that follow the mouse,
// floating sparks while hovered and a ripple on click. Its 3D tilt and magnetic pull are left out: WPF 2D has no
// perspective, and a card that moves under the cursor shifts the rows being clicked. Sparks and ripples stay off
// when Windows' "Animation effects" is off.
static class MagicCard
{
    const double Radius = 300;
    const int Sparks = 12;
    static readonly Random Rng = new();

    public static FrameworkElement Wrap(UIElement content, Color glow, Brush background, Brush line)
    {
        var corner = new CornerRadius(16);
        var spot = Light(glow, 0.15, 0.8);
        var edge = Light(glow, 0.8, 0.4);
        var spotlight = new Border { CornerRadius = corner, Background = spot, Opacity = 0, IsHitTestVisible = false };
        var rim = new Border { CornerRadius = corner, BorderBrush = edge, BorderThickness = new Thickness(1), Opacity = 0, IsHitTestVisible = false };
        var fx = new Canvas { IsHitTestVisible = false };
        var root = new Grid();
        root.Children.Add(new Border { CornerRadius = corner, Background = background, BorderBrush = line, BorderThickness = new Thickness(1) });
        root.Children.Add(spotlight);
        root.Children.Add(fx);
        root.Children.Add(new Border { Padding = new Thickness(4, 4, 4, 2), Child = content });
        root.Children.Add(rim);
        // Sparks and ripples stay inside the rounded card.
        root.SizeChanged += (_, _) => fx.Clip = new RectangleGeometry(new Rect(root.RenderSize), 16, 16);

        var fill = new SolidColorBrush(glow);
        var sparks = new List<Ellipse>();
        var spawn = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromMilliseconds(100) };
        spawn.Tick += (_, _) =>
        {
            if (!Themes.Colors.MotionEnabled || sparks.Count >= Sparks) { spawn.Stop(); return; }
            sparks.Add(Spark(fx, fill, root.ActualWidth, root.ActualHeight));
        };

        root.MouseMove += (_, e) =>
        {
            var p = e.GetPosition(root);
            spot.Center = spot.GradientOrigin = edge.Center = edge.GradientOrigin = p;
        };
        root.MouseEnter += (_, e) =>
        {
            var current = ((SolidColorBrush)root.FindResource("Accent")).Color;
            if (glow != current)
            {
                glow = fill.Color = current;
                spotlight.Background = spot = Light(current, 0.15, 0.8);
                rim.BorderBrush = edge = Light(current, 0.8, 0.4);
            }
            var p = e.GetPosition(root);
            spot.Center = spot.GradientOrigin = edge.Center = edge.GradientOrigin = p;
            Fade(spotlight, 1); Fade(rim, 1);
            if (Themes.Colors.MotionEnabled) spawn.Start();
        };
        root.MouseLeave += (_, _) =>
        {
            Fade(spotlight, 0); Fade(rim, 0);
            spawn.Stop();
            foreach (var s in sparks) Vanish(fx, s);
            sparks.Clear();
        };
        root.PreviewMouseLeftButtonDown += (_, e) => { if (Themes.Colors.MotionEnabled) Ripple(fx, glow, e.GetPosition(root)); };
        return root;
    }

    // A radial light in pixels round the mouse: full alpha `a` at the centre, gone at `end` of the radius.
    static RadialGradientBrush Light(Color c, double a, double end) => new()
    {
        MappingMode = BrushMappingMode.Absolute, RadiusX = Radius, RadiusY = Radius, Center = new Point(-1000, -1000),
        GradientStops = { new GradientStop(Color.FromArgb((byte)(a * 255), c.R, c.G, c.B), 0), new GradientStop(Color.FromArgb(0, c.R, c.G, c.B), end) },
    };

    static void Fade(UIElement e, double to) => e.BeginAnimation(UIElement.OpacityProperty, new DoubleAnimation(to, TimeSpan.FromSeconds(0.3)));

    // A 4 px dot that pops in and drifts up to 50 px and back, as the reference's particles.
    static Ellipse Spark(Canvas fx, Brush fill, double w, double h)
    {
        var scale = new ScaleTransform(0, 0);
        var move = new TranslateTransform();
        var dot = new Ellipse { Width = 4, Height = 4, Fill = fill, RenderTransformOrigin = new Point(0.5, 0.5),
            RenderTransform = new TransformGroup { Children = { scale, move } } };
        Canvas.SetLeft(dot, Rng.NextDouble() * w);
        Canvas.SetTop(dot, Rng.NextDouble() * h);
        fx.Children.Add(dot);
        var pop = new DoubleAnimation(0, 1, TimeSpan.FromSeconds(0.3)) { EasingFunction = new BackEase { EasingMode = EasingMode.EaseOut } };
        scale.BeginAnimation(ScaleTransform.ScaleXProperty, pop);
        scale.BeginAnimation(ScaleTransform.ScaleYProperty, pop);
        var time = TimeSpan.FromSeconds(2 + Rng.NextDouble() * 2);
        move.BeginAnimation(TranslateTransform.XProperty, new DoubleAnimation(0, (Rng.NextDouble() - 0.5) * 100, time) { AutoReverse = true, RepeatBehavior = RepeatBehavior.Forever });
        move.BeginAnimation(TranslateTransform.YProperty, new DoubleAnimation(0, (Rng.NextDouble() - 0.5) * 100, time) { AutoReverse = true, RepeatBehavior = RepeatBehavior.Forever });
        return dot;
    }

    static void Vanish(Canvas fx, Ellipse dot)
    {
        var scale = (ScaleTransform)((TransformGroup)dot.RenderTransform).Children[0];
        var shrink = new DoubleAnimation(0, TimeSpan.FromSeconds(0.3)) { EasingFunction = new BackEase { EasingMode = EasingMode.EaseIn } };
        shrink.Completed += (_, _) => fx.Children.Remove(dot);
        scale.BeginAnimation(ScaleTransform.ScaleXProperty, shrink);
        scale.BeginAnimation(ScaleTransform.ScaleYProperty, shrink);
    }

    // A 10 px disc at the click that grows 50x and fades out in 0.8 s.
    static void Ripple(Canvas fx, Color c, Point p)
    {
        var scale = new ScaleTransform(0, 0);
        var disc = new Ellipse { Width = 10, Height = 10, Fill = new SolidColorBrush(Color.FromArgb(128, c.R, c.G, c.B)),
            RenderTransformOrigin = new Point(0.5, 0.5), RenderTransform = scale };
        Canvas.SetLeft(disc, p.X - 5);
        Canvas.SetTop(disc, p.Y - 5);
        fx.Children.Add(disc);
        var t = TimeSpan.FromSeconds(0.8);
        var ease = new QuadraticEase { EasingMode = EasingMode.EaseOut };
        var grow = new DoubleAnimation(0, 50, t) { EasingFunction = ease };
        scale.BeginAnimation(ScaleTransform.ScaleXProperty, grow);
        scale.BeginAnimation(ScaleTransform.ScaleYProperty, grow);
        var fade = new DoubleAnimation(1, 0, t) { EasingFunction = ease };
        fade.Completed += (_, _) => fx.Children.Remove(disc);
        disc.BeginAnimation(UIElement.OpacityProperty, fade);
    }
}
