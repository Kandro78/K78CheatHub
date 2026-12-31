using System.Windows;
using System.Windows.Media;
using static System.Math;

namespace TrainerApp;

public sealed partial class SeaBackdrop
{
    // Reuse frozen brushes in both the picker and main window.
    static readonly Dictionary<(Brush,double),Pen> pens = new();
    static Pen Stroke(Brush brush,double width)
    {
        if (!pens.TryGetValue((brush,width),out var pen))
        {
            pen = new Pen(brush,width);
            pen.Freeze();
            pens[(brush,width)] = pen;
        }
        return pen;
    }
    static readonly Dictionary<Color,Brush> lights = new();
    static readonly Dictionary<string,Brush> inks = new();
    static Brush Ink(string hex)
    {
        if (!inks.TryGetValue(hex, out var brush))
        {
            brush = new SolidColorBrush((Color)ColorConverter.ConvertFromString(hex));
            brush.Freeze();
            inks[hex] = brush;
        }
        return brush;
    }
    static void DrawAtmosphere(DrawingContext dc, double w, double h, double t)
    {
        var p = Themes.Active;
        var tone = Ink(p.Tone.ToString());
        var accent = Ink(p.Highlight.ToString());
        double s = Min(1,Min(w/300,h/230)), cx=w*.68, cy=h*.36;
        double r=Min(w*.24,h*.32);
        int n=h<200?18:36;
        static double Wrap(double v) => v-Floor(v);
        double X(int i) => w*Wrap(.137+i*.618034);
        double Phase(int i,double speed) => Wrap(i*.38197+t*speed);
        static double Fade(double u) => Sin(PI*u);
        void Ellipse(double x,double y,double rx,double ry,Brush color,double opacity,double angle=0,bool ring=false)
        {
            if(opacity<.004)return;
            dc.PushOpacity(opacity);
            if(angle!=0)dc.PushTransform(new RotateTransform(angle*180/PI,x,y));
            dc.DrawEllipse(ring?null:color,ring?Stroke(color,1):null,new Point(x,y),rx,ry);
            if(angle!=0)dc.Pop();
            dc.Pop();
        }
        void Light(double x,double y,double rx,double ry,Brush color,double opacity)
        {
            Color c=((SolidColorBrush)color).Color;
            if(!lights.TryGetValue(c,out var brush)) lights[c]=brush=Glow(c.R,c.G,c.B);
            Ellipse(x,y,rx,ry,brush,opacity);
        }
        void Line(double x,double y,double x2,double y2,Brush color,double opacity,double width=1)
        {
            dc.PushOpacity(opacity);
            dc.DrawLine(Stroke(color,width),new Point(x,y),new Point(x2,y2));
            dc.Pop();
        }
        void Shape(Brush color,double opacity,params double[] coords)
        {
            var poly=new StreamGeometry();
            using(var g=poly.Open())
            {
                g.BeginFigure(new Point(coords[0],coords[1]),true,true);
                for(int j=2;j<coords.Length;j+=2)g.LineTo(new Point(coords[j],coords[j+1]),true,false);
            }
            poly.Freeze();
            dc.PushOpacity(opacity);
            dc.DrawGeometry(color,null,poly);
            dc.Pop();
        }
        void Star(double x,double y,double size,Brush color,double a)
        {
            double b=size*.18;
            Shape(color,a,x-size,y,x-b,y-b,x,y-size*1.35,x+b,y-b,x+size,y,x+b,y+b,x,y+size*1.35,x-b,y+b);
        }
        switch(p.Name)
        {
            case "Violet":
                Light(cx,cy,r*1.3,r,tone,.22);
                for(int k=-1;k<=1;k+=2)
                {
                    double tilt=k*.29;
                    Ellipse(cx,cy,r,r*.49,accent,.28,tilt,true);
                    for(int i=0;i<10;i++)
                    {
                        double a=i*Tau/10+t*.105*k,dx=r*Cos(a),dy=.49*r*Sin(a);
                        double x=cx+dx*Cos(tilt)-dy*Sin(tilt),y=cy+dx*Sin(tilt)+dy*Cos(tilt);
                        Light(x,y,15*s,15*s,tone,.72);
                        Star(x,y,(5+2*Cos(t+i))*s,accent,.84);
                    }
                }
                break;
            case "Ember":
                for(int i=0;i<8;i++)
                {
                    double u=Phase(i,.05);
                    Light(X(i)+42*Sin(u*4+i),h*(1-u),w*.14,h*.2,Ink("#ac6456"),.22*Fade(u));
                }
                for(int i=0;i<n;i++)
                {
                    double u=Phase(i,.07+i%4*.017),x=X(i)+22*Sin(t+i*4),y=h*(1-u);
                    Light(x,y,10,10,Ink("#ff4014"),.7*Fade(u));
                    Ellipse(x,y,1,1+i%4,Ink("#ffbf6a"),.95*Fade(u),t+i);
                }
                break;
            case "Abyss":
                for(int i=0;i<8;i++)
                {
                    double x=w*(.3+i*.105+.025*Sin(i+t*.31));
                    Shape(Ink("#72eaff"),.049+.023*Sin(i+t*.45),x,0,x+w*.018,0,x-w*.09,h,x-w*.22,h);
                }
                for(int i=0;i<n;i++)
                {
                    double u=Phase(i,.04+i%4*.008),x=X(i)+9*Sin(i+t),y=h*(1-u),b=(2+i%8)*s;
                    Ellipse(x,y,b,b,Ink("#83ecff"),Fade(u)*.46,0,true);
                    Ellipse(x-b*.32,y-b*.56,b*.26,b*.14,Brushes.Azure,Fade(u)*.8,-.4);
                }
                break;
            case "Venom":
                for(int i=0;i<17;i++)
                {
                    double x=X(i),u=Phase(i,.075),y=h*Pow(Min(1,u/.8),1.6);
                    Light(x,h,55,50,tone,.45);
                    if(u<.8)Ellipse(x,y,3*s,(5+u*7)*s,Ink("#c4ff50"),.78*Fade(u));
                    if(u>.76)Ellipse(x,h*.94,(u-.76)*170*s,(u-.76)*30*s,accent,(1-u)*2,0,true);
                }
                break;
            case "Frost":
                for(int i=0;i<20;i++)
                    Light(i*w/19,h*(.12+.09*Sin(i*.36+t*.35)),w*.085,h*.33,i<10?Ink("#90bdff"):Ink("#83ffe8"),.072);
                for(int i=0;i<n;i++)
                {
                    double u=Phase(i,.038+i%3*.012),x=X(i)+28*Sin(i+t*.46),y=h*u,b=(4+i%8)*s;
                    for(int j=0;j<6;j++)
                    {
                        double a=j*PI/3+i+t*.25,dx=b*Cos(a),dy=b*Sin(a);
                        Line(x,y,x+dx,y+dy,Brushes.Azure,Fade(u)*.56);
                        if(i%3==0)
                            for(int k=-1;k<=1;k+=2)
                                Line(x+dx*.79-k*dy*.22,y+dy*.79+k*dx*.22,x+dx*.56,y+dy*.56,Brushes.Azure,Fade(u)*.56);
                    }
                }
                break;
            case "Inferno":
                for(int i=0;i<27;i++)
                {
                    double x=X(i),u=Phase(i,.19),top=h*(1-(.12+.32*Fade(u))*(.8+.2*Sin(i)));
                    Light(x,h,w*.075,1.35*(h-top),tone,.55);
                    var flame=new double[66];
                    for(int j=0;j<=32;j++)
                    {
                        double v=1-Abs(j-16)/16.0;
                        double sway=s*v*(24*Sin(5*u+i+3*v)+11*Sin(i+t*2+v*6));
                        double breadth=(j<16?-1:1)*s*20*(1-v)*(.8+.3*Sin(v*9+i+t));
                        flame[2*j]=x+sway+breadth;
                        flame[2*j+1]=h-v*(h-top);
                    }
                    double tip=flame[32];
                    Shape(Ink("#ff912a"),.42*Fade(u),flame);
                    Ellipse(tip,top-u*h*.17,1.5,4,Brushes.Wheat,Fade(u),.4);
                }
                break;
            case "Sakura":
                for(int i=0;i<n;i++)
                {
                    double u=Phase(i,.046+i%4*.01),x=X(i)+50*Sin(i+t*.49)+u*50,y=h*u,b=s*(4+i%5);
                    double a=t*.9+i,l=b*(.18+.48*Abs(Cos(a)));
                    Ellipse(x,y,b,l,Ink("#ffd3e6"),.84*Fade(u),a);
                    Ellipse(x,y+b*.23,b*.8,l*.55,Ink("#f975ab"),.59*Fade(u),a);
                }
                break;
            case "Midas":
                for(int i=0;i<n;i++)
                {
                    double u=Phase(i,.044),x=X(i),y=h*(1-u),d=s*(5+i%6),b=d*(.12+.65*Abs(Sin(i+t)));
                    Shape(tone,Fade(u)*.67,x-b,y,x,y-d,x+b,y,x,y+d);
                    Shape(Brushes.PaleGoldenrod,Fade(u)*.68,x-b,y,x,y-d,x,y+d);
                    Star(x+b,y,12*s,Brushes.LightYellow,Fade(u)*Pow(Abs(Sin(t+i)),12));
                }
                break;
            case "Blood Moon":
                for(int j=0;j<3;j++)
                {
                    double u=Phase(j,.078),d=r*(.34+.67*u);
                    Ellipse(cx,h*.19,d,d,Ink("#ff4157"),.47*Fade(u),0,true);
                }
                Light(cx,0,r,r,tone,.32+.13*Sin(t*1.6));
                for(int i=0;i<23;i++)
                {
                    double u=Phase(i,.11+i%3*.018),x=X(i),y=h*u;
                    Line(x,y,x+3,y-h*.09,Ink("#ff425b"),.64*Fade(u),1.5);
                }
                break;
            case "Eldritch":
                for(int i=0;i<8;i++)
                {
                    double x=X(i),ex=x,ey=h;
                    var curve=new StreamGeometry();
                    using(var g=curve.Open())
                    {
                        g.BeginFigure(new Point(x,h),false,false);
                        for(int j=0;j<=32;j++)
                        {
                            double u=j/32.0;
                            ex=x+s*(32*Sin(u*6+i+t*.5)+17*Sin(u*11-t*.75));
                            ey=h*(1-u*(.42+.26*Cos(i+t*.34)));
                            g.LineTo(new Point(ex,ey),true,true);
                        }
                    }
                    dc.PushOpacity(.52);dc.DrawGeometry(null,Stroke(tone,1.4),curve);dc.Pop();
                    Light(ex,ey,16,12,tone,.58);
                    Ellipse(ex,ey,7*s,s*(.2+3*Abs(Sin(t*.64+i))),accent,.72);
                    Ellipse(ex,ey,1,3*s,Brushes.Black,.95);
                }
                break;
            case "Monochrome":
                for(int i=0;i<n*2;i++)
                {
                    double u=Phase(i,.39+.1*(i%3)),x=X(i)-u*72,y=h*u;
                    Line(x,y,x+5,y-26,accent,(.14+i%4*.07)*Fade(u));
                    if(u>.82)Ellipse(x,h*.95,120*(u-.82),17*(u-.82),accent,(1-u)*1.8,0,true);
                }
                break;
            case "Nebula":
                Light(cx+r*.7*Sin(t*.17),cy,r*1.35,r*.52,Ink("#b061ff"),.23);
                for(int i=0;i<6;i++)
                {
                    double lastX=0,lastY=0;
                    for(int j=0;j<6;j++)
                    {
                        double x=X(i)+j*w*.032,y=h*(.34+.26*Sin(i*7)+.09*Sin(j*12.98+i+t*.15));
                        Star(x,y,4*s,Brushes.Lavender,.61+.32*Sin(t+i+j));
                        if(j>0)Line(lastX,lastY,x,y,Brushes.Lavender,.32);
                        lastX=x;lastY=y;
                    }
                }
                for(int i=0;i<3;i++)
                {
                    double u=Phase(i,.13),x=w*(1-u),y=h*(.05+i*.13+u*.44);
                    Line(x,y,x+w*.09,y-h*.04,accent,.85*Pow(Fade(u),6),1.5);
                    Light(x,y,10,10,Brushes.Azure,Pow(Fade(u),6));
                }
                break;
            case "Obsidian":
                for(int i=0;i<14;i++)
                {
                    double u=Phase(i,.022),x=X(i)+21*Sin(t*.24+i),y=h*(1-u),b=(16+i%5*7)*s;
                    Shape(Ink("#747585"),.15*Fade(u),x-b*.31,y,x+b*.47,y-b,x+b*.21,y+b*.64);
                    double a=(.13+.45*Pow(Abs(Sin(t*.7+i)),10))*Fade(u);
                    Line(x-b*.31,y,x+b*.47,y-b,accent,a);
                    Line(x+b*.47,y-b,x+b*.21,y+b*.64,accent,a);
                    Line(x+b*.21,y+b*.64,x-b*.31,y,accent,a);
                }
                break;
            case "Halloween":
                for(int i=0;i<12;i++)
                {
                    double u=Phase(i,.051+i%3*.011),x=w*(1.12-1.24*u),y=h*(.22+.16*Sin(i*3+u*9)+.25*(i%2)),b=s*(9+i%5*3);
                    double flap=b*.67*Sin(t*7+i);
                    Light(x,y,b*2,b*2,tone,.4);
                    for(int k=-1;k<=1;k+=2)
                        Shape(Ink("#130921"),.94,x,y-b*.2,x+k*b*.12,y-b*.39,x+k*b*.14,y-b*.12,x+k*b*.55,y-flap*.87-b*.23,x+k*b,y-flap,x+k*b*.77,y-flap*.72,x+k*b*.62,y-flap*.4+b*.14,x+k*b*.34,y+b*.04,x,y+b*.39);
                }
                break;
            case "Christmas":
                for(int i=0;i<25;i++)
                {
                    double x=w*(i+.5)/25,y=h*(.05+.087*Abs(Sin(i*PI/8)));
                    var c=(i%3) switch { 0=>Ink("#ff5949"),1=>Ink("#ffde79"),_=>Ink("#79ffbb") };
                    Light(x,y,21,21,c,.45+.25*Sin(i+t*2));Ellipse(x,y,2.4,3.8,c,.9);
                }
                for(int i=0;i<n;i++)
                {
                    double u=Phase(i,.04+i%3*.03);
                    Ellipse(X(i)+13*Sin(t+i),u*h,1+i%3,1+i%3,Brushes.White,Fade(u)*.8);
                }
                break;
            case "New Year":
                for(int i=0;i<4;i++)
                {
                    double u=Phase(i,.17),x=w*(.19+i*.22),y=h*(.23+.14*(i%2));
                    var c=i switch { 0=>accent,1=>Ink("#a5eaff"),2=>Ink("#f8a6ef"),_=>Ink("#ffbe69") };
                    for(int j=0;j<23;j++)
                    {
                        double a=j*Tau/23,dist=r*(.42+.17*Sin(j*7))*(1-Pow(1-u,3));
                        double dx=Cos(a)*dist,dy=Sin(a)*dist,g=h*.22*u*u;
                        Line(x+.88*dx,y+.88*dy+g*.8,x+dx,y+dy+g,c,.89*Fade(u),1.4);
                    }
                    Light(x,y,45*s,45*s,c,.28*(1-u));
                }
                break;
        }
    }
}
