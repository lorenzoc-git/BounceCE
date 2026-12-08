package com.nokia.mid.appl.boun;

import com.nokia.mid.ui.DeviceControl;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Displayable;
import javax.microedition.midlet.MIDlet;

/* JADX INFO: loaded from: bouncebyja_oucp1q9s.zip:com/nokia/mid/appl/boun/Bounce.class */
public class Bounce extends MIDlet {
    private BounceUI mUI;
    public static final boolean DEBUG = false;

    protected void startApp() {
        if (this.mUI == null) {
            this.mUI = new BounceUI(this);
        }
        DeviceControl.setLights(0, 100);
    }

    protected void pauseApp() {
    }

    public void destroyApp(boolean z) {
        if (this.mUI != null && this.mUI.mCanvas != null) {
            this.mUI.mCanvas.stop();
            this.mUI.saveGameData(3);
        }
        Display.getDisplay(this).setCurrent((Displayable) null);
        this.mUI = null;
    }
}
