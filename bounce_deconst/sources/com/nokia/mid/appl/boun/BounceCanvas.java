package com.nokia.mid.appl.boun;

import com.nokia.mid.sound.Sound;
import java.io.DataInputStream;
import java.io.IOException;
import javax.microedition.lcdui.Font;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

/* JADX INFO: loaded from: bouncebyja_oucp1q9s.zip:com/nokia/mid/appl/boun/BounceCanvas.class */
public class BounceCanvas extends TileCanvas {
    public int mSplashIndex;
    public Image mSplashImage;
    private int mSplashTimer;
    protected Sound mSoundHoop;
    protected Sound mSoundPickup;
    protected Sound mSoundPop;
    private BounceUI mUI;
    public Ball mBall;
    public int numRings;
    public int numLives;
    public int mScore;
    public int bonusCntrValue;
    public int mLevelDisCntr;
    public boolean mLeaveGame;
    public boolean mOpenExitFlag;
    public boolean mPaintUIFlag;
    public final Font TEXT_FONT;
    public Image mFullScreenBuffer;
    public Graphics mFullScreenGraphics;
    public boolean mClearScreenFlag;
    private boolean mCheat;
    public boolean mInvincible;
    private int mCheatSeq;
    private static final String[] SPLASH_NAME = {BounceConst.SPLASH_NAME_NOKIA, BounceConst.SPLASH_NAME_BOUNCE};
    public long mRepaintTime;
    public int mRepaintCount;
    public boolean mIncomingCall;

    public BounceCanvas(BounceUI bounceUI, int i) {
        super(bounceUI.mDisplay);
        this.TEXT_FONT = Font.getFont(32, 0, 8);
        this.mFullScreenGraphics = null;
        this.mCheat = false;
        this.mInvincible = false;
        this.mCheatSeq = 0;
        this.mRepaintTime = 0L;
        this.mRepaintCount = 0;
        this.mIncomingCall = true;
        this.mUI = bounceUI;
        this.mSoundHoop = loadSound(BounceConst.SOUND_HOOP_NAME);
        this.mSoundPickup = loadSound(BounceConst.SOUND_PICKUP_NAME);
        this.mSoundPop = loadSound(BounceConst.SOUND_POP_NAME);
        try {
            this.mFullScreenBuffer = Image.createImage(128, 128);
        } catch (Exception e) {
        }
        this.mSplashIndex = 1;
        try {
            this.mSplashImage = Image.createImage(SPLASH_NAME[this.mSplashIndex]);
        } catch (IOException e2) {
            this.mSplashImage = Image.createImage(1, 1);
        }
        start();
    }

    public void resetGame(int i) {
        this.mLevelNum = i;
        this.numRings = 0;
        this.numLives = 3;
        this.mScore = 0;
        this.mLeaveGame = false;
        this.mOpenExitFlag = false;
        this.mClearScreenFlag = false;
        createNewLevel();
    }

    public void resetGame(int i, int i2) {
        this.mLevelNum = this.mUI.mSavedLevel;
        this.numRings = this.mUI.mSavedRings;
        this.numLives = this.mUI.mSavedLives;
        this.mScore = this.mUI.mSavedScore;
        disposeLevel();
        loadLevel(this.mLevelNum);
        resetTiles();
        this.mLevelDisCntr = BounceConst.LEVEL_DISPLAY_TIME;
        this.mPaintUIFlag = true;
        if (this.mUI.mSavedRespawnX != this.mStartCol && this.mUI.mSavedRespawnY != this.mStartRow) {
            this.tileMap[this.mUI.mSavedRespawnY][this.mUI.mSavedRespawnX] = (short) (8 | (this.tileMap[this.mUI.mSavedRespawnY][this.mUI.mSavedRespawnX] & 64));
        }
        createBufferFocused(i, i2, this.mUI.mSavedSize, this.mUI.mSavedXSpeed, this.mUI.mSavedYSpeed);
        this.mBall.setRespawn(this.mUI.mSavedRespawnX, this.mUI.mSavedRespawnY);
        this.mBall.speedBonusCntr = this.mUI.mSavedSpeedBonus;
        this.mBall.gravBonusCntr = this.mUI.mSavedGravBonus;
        this.mBall.jumpBonusCntr = this.mUI.mSavedJumpBonus;
    }

    private void createNewLevel() {
        disposeLevel();
        loadLevel(this.mLevelNum);
        this.numRings = 0;
        this.mLevelDisCntr = BounceConst.LEVEL_DISPLAY_TIME;
        this.mPaintUIFlag = true;
        createBufferFocused((this.mStartCol * 12) + (this.mStartBallSize >> 1), (this.mStartRow * 12) + (this.mStartBallSize >> 1), this.mStartBallSize, 0, 0);
        this.mBall.setRespawn(this.mStartCol, this.mStartRow);
    }

    public void createBufferFocused(int i, int i2, int i3, int i4, int i5) {
        int i6 = i / 12;
        int i7 = i2 / 12;
        if (i < 64) {
            this.scrollFlag = false;
            this.scrollOffset = 64;
            this.rightDrawEdge = 128;
            this.leftDrawEdge = 0;
            this.tileX = 0;
        } else if (i > (this.mTileMapWidth * 12) - 64) {
            this.scrollFlag = false;
            this.scrollOffset = 92;
            this.rightDrawEdge = BounceConst.BUFFER_WIDTH;
            this.leftDrawEdge = 28;
            this.tileX = this.mTileMapWidth - 13;
        } else {
            this.scrollFlag = true;
            this.scrollOffset = 0;
            this.rightDrawEdge = 143;
            this.leftDrawEdge = 15;
            this.tileX = i6 - 6;
        }
        this.divisorLine = BounceConst.BUFFER_WIDTH;
        this.tileY = (i7 / 7) * 7;
        this.divTileX = this.tileX + 13;
        this.divTileY = this.tileY;
        this.mBall = new Ball(i - (this.tileX * 12), (i2 - (this.tileY * 12)) - 1, i3, this);
        this.mBall.xSpeed = i4;
        this.mBall.ySpeed = i5;
        createNewBuffer();
    }

    public void checkData() {
        if (this.mLevelNum > this.mUI.mBestLevel) {
            this.mUI.mBestLevel = this.mLevelNum;
            this.mUI.saveGameData(1);
        }
        if (this.mScore > this.mUI.mBestScore) {
            this.mUI.mBestScore = this.mScore;
            this.mUI.mNewBestScore = true;
            this.mUI.saveGameData(2);
        }
        this.mUI.mLastScore = this.mScore;
    }

    public void screenFlip() {
        int i = this.mBall.xPos / 12;
        int i2 = (this.mBall.xPos - (i * 12)) - 6;
        cleanBuffer(false);
        if (this.mBall.yPos < 0) {
            this.tileY -= 7;
            this.divTileY -= 7;
            this.mBall.yPos += 84;
        } else if (this.mBall.yPos > 96) {
            this.tileY += 7;
            this.divTileY += 7;
            this.mBall.yPos -= 84;
        }
        if (!this.scrollFlag && this.tileX - (13 - (this.divisorLine / 12)) == 0) {
            if (this.divisorLine < this.mBall.xPos) {
                this.mBall.xPos -= this.divisorLine;
            } else {
                this.mBall.xPos = (this.mBall.xPos - this.divisorLine) + BounceConst.BUFFER_WIDTH;
            }
            this.tileX = 0;
            this.leftDrawEdge = 0;
            this.rightDrawEdge = 128;
            this.scrollOffset = 64;
        } else if (!this.scrollFlag) {
            this.tileX = this.mTileMapWidth - 13;
            this.leftDrawEdge = 28;
            this.rightDrawEdge = BounceConst.BUFFER_WIDTH;
            if (this.mBall.xPos > this.divisorLine) {
                this.mBall.xPos = BounceConst.BUFFER_WIDTH - ((this.divisorLine + BounceConst.BUFFER_WIDTH) - this.mBall.xPos);
            } else {
                this.mBall.xPos = BounceConst.BUFFER_WIDTH - (this.divisorLine - this.mBall.xPos);
            }
            this.scrollOffset = 92;
        } else {
            if (this.mBall.xPos > this.divisorLine) {
                this.tileX = ((this.tileX - 13) + i) - 6;
            } else {
                this.tileX = (this.tileX + i) - 6;
            }
            if (this.tileX < 0) {
                i2 += this.tileX * 12;
                this.tileX = 0;
            } else if (this.tileX > (this.mTileMapWidth - 13) - 1) {
                i2 += (((this.tileX - this.mTileMapWidth) - 13) - 1) * 12;
                this.tileX = (this.mTileMapWidth - 13) - 1;
            }
            this.leftDrawEdge = 14 + i2;
            this.rightDrawEdge = BounceConst.RIGHT_START_POS + i2;
            this.mBall.xPos = 78 + i2;
        }
        this.divTileX = this.tileX + 13;
        this.divisorLine = BounceConst.BUFFER_WIDTH;
        createNewBuffer();
    }

    public void add2Score(int i) {
        this.mScore += i;
        this.mPaintUIFlag = true;
    }

    public void paint2Buffer() {
        if (this.mFullScreenGraphics == null) {
            this.mFullScreenGraphics = this.mFullScreenBuffer.getGraphics();
        }
        if (this.mBall != null) {
            this.mBall.paint(this.mGameGraphics);
        }
        while (!this.hoopImageList.isEmpty()) {
            this.mGameGraphics.drawImage((Image) this.hoopImageList.firstElement(), ((Integer) this.hoopXPosList.firstElement()).intValue(), ((Integer) this.hoopYPosList.firstElement()).intValue(), 20);
            this.hoopImageList.removeElementAt(0);
            this.hoopXPosList.removeElementAt(0);
            this.hoopYPosList.removeElementAt(0);
        }
        if (this.mGameBuffer != null) {
            if (this.leftDrawEdge < this.rightDrawEdge) {
                this.mFullScreenGraphics.drawImage(this.mGameBuffer, -this.leftDrawEdge, 0, 20);
            } else {
                this.mFullScreenGraphics.drawImage(this.mGameBuffer, -this.leftDrawEdge, 0, 20);
                this.mFullScreenGraphics.drawImage(this.mGameBuffer, BounceConst.BUFFER_WIDTH - this.leftDrawEdge, 0, 20);
            }
        }
        if (this.mLevelDisCntr != 0) {
            this.mFullScreenGraphics.setColor(BounceConst.TEXT_COLOUR);
            this.mFullScreenGraphics.setFont(this.TEXT_FONT);
            this.mFullScreenGraphics.drawString(this.mLevelNumStr, 44, 84, 20);
        }
        if (this.mPaintUIFlag) {
            this.mFullScreenGraphics.setColor(BounceConst.UI_COLOUR);
            this.mFullScreenGraphics.fillRect(0, 97, 128, 32);
            for (int i = 0; i < this.numLives; i++) {
                this.mFullScreenGraphics.drawImage(this.mUILife, 5 + (i * (this.mUILife.getWidth() - 1)), 99, 20);
            }
            for (int i2 = 0; i2 < this.mTotalNumRings - this.numRings; i2++) {
                this.mFullScreenGraphics.drawImage(this.mUIRing, 5 + (i2 * (this.mUIRing.getWidth() - 1)), 112, 20);
            }
            this.mFullScreenGraphics.setColor(BounceConst.TEXT_COLOUR);
            this.mFullScreenGraphics.drawString(zeroString(this.mScore), 64, 100, 20);
            if (this.bonusCntrValue != 0) {
                this.mFullScreenGraphics.setColor(BounceConst.BONUS_COLOUR);
                this.mFullScreenGraphics.fillRect(1, 128 - ((3 * this.bonusCntrValue) / 30), 5, 128);
            }
            this.mPaintUIFlag = false;
        }
    }

    public void paint(Graphics graphics) {
        if (this.mSplashIndex != -1) {
            if (this.mSplashImage != null) {
                graphics.setColor(0);
                graphics.fillRect(0, 0, this.mWidth, this.mHeight);
                graphics.drawImage(this.mSplashImage, this.mWidth >> 1, this.mHeight >> 1, 3);
                return;
            }
            return;
        }
        if (this.mClearScreenFlag) {
            graphics.setColor(0);
            graphics.fillRect(0, 0, this.mWidth, this.mHeight);
            this.mClearScreenFlag = false;
            return;
        }
        graphics.drawImage(this.mFullScreenBuffer, 0, 0, 20);
    }

    @Override // com.nokia.mid.appl.boun.TileCanvas
    public void run() {
        if (this.mLoadLevelFlag) {
            createNewLevel();
            repaint();
            return;
        }
        if (this.mSplashIndex != -1) {
            if (this.mSplashImage == null || this.mSplashImage == null) {
                this.mIncomingCall = false;
                this.mUI.displayMainMenu();
            } else if (this.mSplashTimer > 30) {
                this.mSplashImage = null;
                Runtime.getRuntime().gc();
                switch (this.mSplashIndex) {
                    case 0:
                        this.mSplashIndex = 1;
                        try {
                            this.mSplashImage = Image.createImage(SPLASH_NAME[this.mSplashIndex]);
                        } catch (IOException e) {
                            this.mSplashImage = Image.createImage(1, 1);
                        }
                        repaint();
                        break;
                    case 1:
                        this.mSplashIndex = -1;
                        this.mIncomingCall = false;
                        this.mUI.displayMainMenu();
                        break;
                }
                this.mSplashTimer = 0;
            } else {
                this.mSplashTimer++;
            }
            repaint();
            return;
        }
        if (this.mLevelDisCntr != 0) {
            this.mLevelDisCntr--;
        }
        if (this.mBall.yPos < 0 || this.mBall.yPos > 96) {
            screenFlip();
        } else {
            cleanBuffer(true);
            this.mBall.update();
            testScroll(this.mBall.xPos, this.mBall.xOffset);
        }
        if (this.mBall.ballState == 1) {
            if (this.numLives < 0) {
                checkData();
                stop();
                this.mIncomingCall = false;
                this.mUI.gameOver();
                return;
            }
            int i = this.mBall.respawnX;
            int i2 = this.mBall.respawnY;
            int i3 = this.mBall.respawnSize;
            createBufferFocused((this.mBall.respawnX * 12) + (this.mBall.respawnSize >> 1), (this.mBall.respawnY * 12) + (this.mBall.respawnSize >> 1), this.mBall.respawnSize, 0, 0);
            this.mBall.respawnX = i;
            this.mBall.respawnY = i2;
            this.mBall.respawnSize = i3;
        }
        if (this.mNumMoveObj != 0) {
            updateMovingSpikeObj();
        }
        if (this.numRings == this.mTotalNumRings) {
            this.mOpenExitFlag = true;
        }
        if (this.mOpenExitFlag && this.mExitPos != -1) {
            int i4 = this.leftDrawEdge;
            int i5 = this.rightDrawEdge;
            if (this.mExitPos <= this.divisorLine) {
                if (this.leftDrawEdge > this.divisorLine) {
                    i4 = this.leftDrawEdge - BounceConst.BUFFER_WIDTH;
                }
                if (this.rightDrawEdge > this.divisorLine) {
                    i5 = this.rightDrawEdge - BounceConst.BUFFER_WIDTH;
                }
            }
            if (this.mExitPos > this.divisorLine) {
                if (this.leftDrawEdge < this.divisorLine) {
                    i4 = this.leftDrawEdge + BounceConst.BUFFER_WIDTH;
                }
                if (this.rightDrawEdge < this.divisorLine) {
                    i5 = this.rightDrawEdge + BounceConst.BUFFER_WIDTH;
                }
            }
            if (this.mExitPos >= i4 && this.mExitPos <= i5) {
                if (this.mOpenFlag) {
                    this.mExitPos = -1;
                    this.mOpenExitFlag = false;
                } else {
                    openExit();
                }
                short[] sArr = this.tileMap[this.mTopLeftExitTileRow];
                int i6 = this.mTopLeftExitTileCol;
                sArr[i6] = (short) (sArr[i6] | 128);
                short[] sArr2 = this.tileMap[this.mTopLeftExitTileRow];
                int i7 = this.mTopLeftExitTileCol + 1;
                sArr2[i7] = (short) (sArr2[i7] | 128);
                short[] sArr3 = this.tileMap[this.mTopLeftExitTileRow + 1];
                int i8 = this.mTopLeftExitTileCol;
                sArr3[i8] = (short) (sArr3[i8] | 128);
                short[] sArr4 = this.tileMap[this.mTopLeftExitTileRow + 1];
                int i9 = this.mTopLeftExitTileCol + 1;
                sArr4[i9] = (short) (sArr4[i9] | 128);
                cleanBuffer(true);
            }
        }
        this.bonusCntrValue = 0;
        if (this.mBall.speedBonusCntr != 0 || this.mBall.gravBonusCntr != 0 || this.mBall.jumpBonusCntr != 0) {
            if (this.mBall.speedBonusCntr > this.bonusCntrValue) {
                this.bonusCntrValue = this.mBall.speedBonusCntr;
            }
            if (this.mBall.gravBonusCntr > this.bonusCntrValue) {
                this.bonusCntrValue = this.mBall.gravBonusCntr;
            }
            if (this.mBall.jumpBonusCntr > this.bonusCntrValue) {
                this.bonusCntrValue = this.mBall.jumpBonusCntr;
            }
            if (this.bonusCntrValue % 30 == 0 || this.bonusCntrValue == 1) {
                this.mPaintUIFlag = true;
            }
        }
        scrollBuffer(this.mBall.xPos, this.mBall.xOffset, 16);
        paint2Buffer();
        repaint();
        if (this.mLeaveGame) {
            this.mLeaveGame = false;
            this.mOpenExitFlag = false;
            this.mLoadLevelFlag = true;
            this.mLevelNum++;
            add2Score(BounceConst.EXIT_POINTS);
            checkData();
            if (this.mLevelNum >= 11) {
                this.mIncomingCall = false;
                this.mUI.displayGameOver();
            } else {
                this.mIncomingCall = false;
                this.mUI.displayLevelComplete();
                this.mClearScreenFlag = false;
                repaint();
            }
        }
    }

    public void keyPressed(int i) {
        if (this.mSplashIndex != -1) {
            this.mSplashTimer = 31;
        }
        if (this.mBall == null) {
            return;
        }
        switch (i) {
            case -7:
            case BounceConst.GAME_DATA_VALID /* -6 */:
                this.mIncomingCall = false;
                this.mUI.displayMainMenu();
                break;
            case -5:
                break;
            case 49:
                if (this.mCheat) {
                    this.mLoadLevelFlag = true;
                    int i2 = this.mLevelNum - 1;
                    this.mLevelNum = i2;
                    if (i2 < 1) {
                        this.mLevelNum = 11;
                    }
                }
                break;
            case 51:
                if (this.mCheat) {
                    this.mLoadLevelFlag = true;
                    int i3 = this.mLevelNum + 1;
                    this.mLevelNum = i3;
                    if (i3 > 11) {
                        this.mLevelNum = 1;
                    }
                }
                break;
            case BounceConst.IMG_TRI_BOT_RIGHT /* 55 */:
                if (this.mCheatSeq == 0 || this.mCheatSeq == 2) {
                    this.mCheatSeq++;
                } else {
                    this.mCheatSeq = 0;
                }
                break;
            case BounceConst.IMG_TRI_TOP_RIGHT /* 56 */:
                if (this.mCheatSeq == 1 || this.mCheatSeq == 3) {
                    this.mCheatSeq++;
                } else if (this.mCheatSeq == 5) {
                    this.mSoundHoop.play(1);
                    this.mInvincible = true;
                    this.mCheatSeq = 0;
                } else {
                    this.mCheatSeq = 0;
                }
                break;
            case BounceConst.IMG_TRI_TOP_LEFT /* 57 */:
                if (this.mCheatSeq == 4) {
                    this.mCheatSeq++;
                } else if (this.mCheatSeq == 5) {
                    this.mSoundPop.play(1);
                    this.mCheat = true;
                    this.mCheatSeq = 0;
                } else {
                    this.mCheatSeq = 0;
                }
                break;
            default:
                switch (getGameAction(i)) {
                    case 1:
                        this.mBall.setDirection(8);
                        break;
                    case 2:
                        this.mBall.setDirection(1);
                        break;
                    case 5:
                        this.mBall.setDirection(2);
                        break;
                    case 6:
                        this.mBall.setDirection(4);
                        break;
                }
                break;
        }
    }

    public void keyReleased(int i) {
        if (this.mBall == null) {
        }
        switch (getGameAction(i)) {
            case 1:
                this.mBall.releaseDirection(8);
                break;
            case 2:
                this.mBall.releaseDirection(1);
                break;
            case 5:
                this.mBall.releaseDirection(2);
                break;
            case 6:
                this.mBall.releaseDirection(4);
                break;
        }
    }

    public static String zeroString(int i) {
        String str;
        if (i < 100) {
            str = "0000000";
        } else if (i < 1000) {
            str = "00000";
        } else if (i < 10000) {
            str = "0000";
        } else if (i < 100000) {
            str = "000";
        } else if (i < 1000000) {
            str = "00";
        } else if (i < 10000000) {
            str = "0";
        } else {
            str = "";
        }
        return new StringBuffer().append(str).append(i).toString();
    }

    protected Sound loadSound(String str) {
        Sound sound;
        byte[] bArr = new byte[100];
        DataInputStream dataInputStream = new DataInputStream(getClass().getResourceAsStream(str));
        try {
            int i = dataInputStream.read(bArr);
            dataInputStream.close();
            byte[] bArr2 = new byte[i];
            System.arraycopy(bArr, 0, bArr2, 0, i);
            sound = new Sound(bArr2, 1);
        } catch (IOException e) {
            sound = new Sound(BounceConst.LIFE_POINTS, 500L);
            sound.play(3);
        }
        return sound;
    }

    public void hideNotify() {
        if (this.mIncomingCall) {
            if (this.mBall != null) {
                this.mBall.resetDirections();
            }
            this.mUI.displayMainMenu();
        }
        this.mIncomingCall = true;
    }

    public void resetTiles() {
        for (int i = 0; i < this.mTileMapHeight; i++) {
            for (int i2 = 0; i2 < this.mTileMapWidth; i2++) {
                byte b = (byte) (this.tileMap[i][i2] & 65407 & (-65));
                switch (b) {
                    case 7:
                    case 29:
                        if (tileNotSavedAsActive(i, i2, b)) {
                            this.tileMap[i][i2] = (short) (0 | (this.tileMap[i][i2] & 64));
                        }
                        break;
                    case 13:
                        if (tileNotSavedAsActive(i, i2, b)) {
                            this.tileMap[i][i2] = (short) (17 | (this.tileMap[i][i2] & 64));
                        }
                        break;
                    case 14:
                        if (tileNotSavedAsActive(i, i2, b)) {
                            this.tileMap[i][i2] = (short) (18 | (this.tileMap[i][i2] & 64));
                        }
                        break;
                    case 15:
                        if (tileNotSavedAsActive(i, i2, b)) {
                            this.tileMap[i][i2] = (short) (19 | (this.tileMap[i][i2] & 64));
                        }
                        break;
                    case 16:
                        if (tileNotSavedAsActive(i, i2, b)) {
                            this.tileMap[i][i2] = (short) (20 | (this.tileMap[i][i2] & 64));
                        }
                        break;
                    case 21:
                        if (tileNotSavedAsActive(i, i2, b)) {
                            this.tileMap[i][i2] = (short) (25 | (this.tileMap[i][i2] & 64));
                        }
                        break;
                    case 22:
                        if (tileNotSavedAsActive(i, i2, b)) {
                            this.tileMap[i][i2] = (short) (26 | (this.tileMap[i][i2] & 64));
                        }
                        break;
                    case 23:
                        if (tileNotSavedAsActive(i, i2, b)) {
                            this.tileMap[i][i2] = (short) (27 | (this.tileMap[i][i2] & 64));
                        }
                        break;
                    case 24:
                        if (tileNotSavedAsActive(i, i2, b)) {
                            this.tileMap[i][i2] = (short) (28 | (this.tileMap[i][i2] & 64));
                        }
                        break;
                }
            }
        }
    }

    public boolean tileNotSavedAsActive(int i, int i2, byte b) {
        for (int i3 = 0; i3 < this.mUI.mSavedTileCount; i3++) {
            if (this.mUI.mSavedTiles[i3][0] == i && this.mUI.mSavedTiles[i3][1] == i2) {
                return false;
            }
        }
        return true;
    }
}
