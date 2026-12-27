package io.github.codalilitari.openbattleblitz;

public final class Controls {
    private static void check(boolean good) { if (!good) throw new AssertionError("mobile input"); }
    public static void main(String[] args) {
        InputMap m=new InputMap(1600,900);
        check(m.left==125 && m.top==0 && m.width==1350 && m.height==900);
        check(m.stageX(124)==-1 && m.stageX(125)==0 && m.stageX(1474)==599 && m.stageX(1475)==-1);
        check(m.stageY(899)==399 && m.stageY(900)==-1);
        m=new InputMap(1080,900);
        check(m.top==90 && m.stageY(89)==-1 && m.stageY(90)==0 && m.stageY(809)==399);
        for (int w:new int[]{600,720,960,1200}) {
            m=new InputMap(w,400);
            check(m.onStick(m.dpadX,m.padY) && m.button(m.dpadX,m.padY)==0);
            check(!m.onStick(m.punchX,m.padY));
            check(m.button(m.dpadX-m.r,m.padY-m.r)==(1|8));
            check(m.button(m.dpadX+m.r,m.padY)==2);
            check(m.button(m.dpadX,m.padY+m.r)==4);
            check(m.button(m.punchX,m.padY)==16 && m.button(m.kickX,m.padY)==32);
            check(m.button(m.pauseX,m.topY)==64);
            check(m.button(m.settingsX,m.topY)==256);
            check(m.button(w/2f,200)==0);
            check(m.button(m.powerX,m.powerY,true)==512 && m.button(m.powerX,m.powerY)==0);
            for (int side=0;side<2;++side) {
                InputMap.Half h=m.halves[side];
                check(m.pairedButton(h.left+h.r,h.y)==(2<<(side*10)));
                check(m.pairedButton(h.z,h.y)==(16<<(side*10)));
                check(m.pairedButton(h.x,h.y)==(32<<(side*10)));
                check(m.pairedButton(h.c,h.cy)==(512<<(side*10)));
                check(m.pairedButton(h.left,h.y)==0 && m.onStick(h.left,h.y,true));
            }
        }
        InputMap.Devices pads=new InputMap.Devices();
        pads.set(1,96,16);
        pads.set(1,99,16);
        pads.set(1,96,0);
        check(pads.state()==16);
        pads.set(7,-1,2|4);
        pads.set(7,96,16);
        check(pads.state(true)==(16 | ((2|4|16)<<10)));
        pads.set(1,99,0);
        check(pads.state(true)==((2|4|16)<<10));
        pads.set(1,99,16);
        pads.remove(7);
        check(pads.state()==16);
        pads.set(2,102,4);
        pads.remove(1);
        check(pads.state()==4 && pads.state(true)==(4<<10));
        pads.set(9,96,512);
        check(pads.state(true)==(512|(4<<10)));
        pads.clear();
        check(pads.state()==0);
        System.out.println("Android touch, controller removal and letterbox mapping passed");
    }
}
