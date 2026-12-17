import javax.microedition.midlet.MIDlet;
import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

public class Bench extends MIDlet {
    static class Counter {
        int a = 1;
        int b = 3;
        int step(int x) {
            int t = a + x;
            a = b ^ t;
            b = t + 7;
            return a;
        }
    }

    static class BenchCanvas extends Canvas implements Runnable {
        private final MIDlet owner;
        private boolean started;
        private String status = "Running...";

        BenchCanvas(MIDlet owner) {
            this.owner = owner;
            setFullScreenMode(true);
        }

        protected void paint(Graphics g) {
            g.setColor(0x102030);
            g.fillRect(0, 0, getWidth(), getHeight());
            g.setColor(0xffffff);
            g.drawString(status, 4, 4, Graphics.TOP | Graphics.LEFT);
        }

        public void run() {
            /* 1. Pure integer bytecode loop (measures dispatch overhead) */
            long t0 = System.currentTimeMillis();
            int acc = 0;
            for (int i = 0; i < 600000; i++) {
                acc = (acc * 3 + i) ^ (i >>> 2);
            }
            long tInt = System.currentTimeMillis() - t0;
            System.out.println("[BENCH:1] int=" + tInt + "ms");

            /* 2. Field + virtual call hot loop (measures CP/method resolution) */
            t0 = System.currentTimeMillis();
            Counter c = new Counter();
            int fc = 0;
            for (int i = 0; i < 150000; i++) {
                fc += c.step(i);
            }
            long tCall = System.currentTimeMillis() - t0;
            System.out.println("[BENCH:2] call=" + tCall + "ms");

            /* 3. Array loop */
            t0 = System.currentTimeMillis();
            int[] arr = new int[256];
            for (int r = 0; r < 800; r++) {
                for (int i = 0; i < 256; i++) {
                    arr[i] = (arr[(i + 1) & 255] + r + i) ^ 0x55aa;
                }
            }
            long tArr = System.currentTimeMillis() - t0;
            System.out.println("[BENCH:3] arr=" + tArr + "ms");

            /* 4. gfx_arc (heavy double/atan2/sin/cos in baseline) */
            Image img = Image.createImage(240, 240);
            Graphics ig = img.getGraphics();
            t0 = System.currentTimeMillis();
            for (int i = 0; i < 16; i++) {
                ig.setColor(0x00ff00 | (i & 0xff));
                ig.fillArc(40, 40, 120, 120, (i * 19) % 360, 135);
                ig.setColor(0xffff00);
                ig.drawArc(30, 30, 140, 140, (i * 23) % 360, 210);
            }
            long tArc = System.currentTimeMillis() - t0;
            System.out.println("[BENCH:4] arc=" + tArc + "ms");

            /* 5. gfx_blit + fillRect */
            Image spr = Image.createImage(64, 64);
            Graphics sg = spr.getGraphics();
            sg.setColor(0xff4080);
            sg.fillRect(0, 0, 64, 64);
            t0 = System.currentTimeMillis();
            for (int i = 0; i < 200; i++) {
                ig.fillRect(0, 0, 240, 240);
                ig.drawImage(spr, (i * 5) & 127, (i * 3) & 127, Graphics.TOP | Graphics.LEFT);
            }
            long tBlit = System.currentTimeMillis() - t0;

            System.out.println("[BENCH] int=" + tInt + "ms call=" + tCall + "ms arr=" + tArr
                    + "ms arc=" + tArc + "ms blit=" + tBlit + "ms chk=" + (acc ^ fc ^ arr[7]));
            status = "int=" + tInt + " call=" + tCall + " arc=" + tArc;
            repaint();
            serviceRepaints();
            owner.notifyDestroyed();
        }

        void startOnce() {
            if (!started) {
                started = true;
                new Thread(this).start();
            }
        }
    }

    private BenchCanvas canvas;

    protected void startApp() {
        if (canvas == null) {
            canvas = new BenchCanvas(this);
            Display.getDisplay(this).setCurrent(canvas);
            canvas.startOnce();
        }
    }

    protected void pauseApp() {}
    protected void destroyApp(boolean unconditional) {}
}
