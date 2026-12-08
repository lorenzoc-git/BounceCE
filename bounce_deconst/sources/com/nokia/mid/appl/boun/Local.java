package com.nokia.mid.appl.boun;

import java.io.DataInputStream;
import java.io.InputStream;

/* JADX INFO: loaded from: bouncebyja_oucp1q9s.zip:com/nokia/mid/appl/boun/Local.class */
public class Local {
    public static final short QHJ_BOUN_INSTRUCTIONS_PART_1 = 0;
    public static final short QHJ_BOUN_INSTRUCTIONS_PART_2 = 1;
    public static final short QHJ_BOUN_INSTRUCTIONS_PART_3 = 2;
    public static final short QHJ_BOUN_INSTRUCTIONS_PART_4 = 3;
    public static final short QHJ_BOUN_INSTRUCTIONS_PART_5 = 4;
    public static final short QHJ_BOUN_INSTRUCTIONS_PART_6 = 5;
    public static final short QTJ_BOUN_BACK = 6;
    public static final short QTJ_BOUN_CONGRATULATIONS = 7;
    public static final short QTJ_BOUN_CONTINUE = 8;
    public static final short QTJ_BOUN_EXIT = 9;
    public static final short QTJ_BOUN_GAME_NAME = 10;
    public static final short QTJ_BOUN_GAME_OVER = 11;
    public static final short QTJ_BOUN_HIGH_SCORES = 12;
    public static final short QTJ_BOUN_INSTRUCTIONS = 13;
    public static final short QTJ_BOUN_LEVEL = 14;
    public static final short QTJ_BOUN_LEVEL_COMPLETED = 15;
    public static final short QTJ_BOUN_NEW_GAME = 16;
    public static final short QTJ_BOUN_NEW_HIGH_SCORE = 17;
    public static final short QTJ_BOUN_NEXT = 18;
    public static final short QTJ_BOUN_OK = 19;
    public static final short QTJ_BOUN_PAUSE = 20;
    private static Local loc = null;
    public static final String phoneLang = System.getProperty("microedition.locale");

    private Local() {
    }

    private static String replace(String str, String str2, String str3) {
        int iIndexOf = str.indexOf(str2);
        return iIndexOf >= 0 ? new StringBuffer().append(str.substring(0, iIndexOf)).append(str3).append(str.substring(iIndexOf + str2.length())).toString() : str;
    }

    public static synchronized String getText(int i) {
        return getText(i, null);
    }

    public static synchronized String getText(int i, String[] strArr) {
        try {
            if (loc == null) {
                loc = new Local();
            }
            InputStream resourceAsStream = loc.getClass().getResourceAsStream(new StringBuffer().append("/lang.").append(phoneLang).toString());
            if (resourceAsStream == null) {
                resourceAsStream = loc.getClass().getResourceAsStream("/lang.xx");
            }
            if (resourceAsStream == null) {
                return "NoLang";
            }
            DataInputStream dataInputStream = new DataInputStream(resourceAsStream);
            dataInputStream.skipBytes(i * 2);
            dataInputStream.skipBytes((dataInputStream.readShort() - (i * 2)) - 2);
            String utf = dataInputStream.readUTF();
            dataInputStream.close();
            if (strArr != null) {
                if (strArr.length == 1) {
                    utf = replace(utf, "%U", strArr[0]);
                } else {
                    for (int i2 = 0; i2 < strArr.length; i2++) {
                        utf = replace(utf, new StringBuffer().append("%").append(i2).append("U").toString(), strArr[i2]);
                    }
                }
            }
            return utf;
        } catch (Exception e) {
            return "Err";
        }
    }
}
