"""Build a bootable 20 MB DOS HDD from the user's official 720K FreeDOS floppy."""
from dataclasses import dataclass,field
import argparse,hashlib,re,struct,zipfile
from pathlib import Path
from harddisk import C,H,S,BYTES

BOOT=Path(__file__).parent/"media/mbr_hd20.bin"
START=S; ROOT_ENTRIES=224; SPC=16; FATSECS=8; BPS=512
APPS=("WORKS","SKYGLOBE","DERIVE","QBASIC")
EXPECTED="cbca90627b944319f02043bc41f1715ff5366b23e5e8e75aa3ca23bb564e0789"

def n83(name):
    x=name.upper().split(".")
    if len(x)>2 or not 1<=len(x[0])<=8 or len(x[-1])>3 and len(x)==2 or not re.fullmatch(r"[A-Z0-9_!#$%&'()@^+`{}~.-]+",name.upper()):
        raise ValueError(f"O nome {name!r} não cabe em DOS 8.3.")
    return (x[0].ljust(8)+(x[1] if len(x)==2 else "").ljust(3)).encode("ascii")

def fatget(fat,i):
    a=i*3//2;pair=int.from_bytes(fat[a:a+2],"little")
    return (pair>>4 if i&1 else pair&4095)

class FatReader:
    def __init__(self,img):
        if len(img)!=737280 or img[510:512]!=b'\x55\xaa':raise ValueError("É necessário 720k/x86BOOT.img.")
        self.img=img
        self.fat=img[512:2048]
        self.root=img[3584:7168]
    def chain(self,i):
        out=[];seen=set()
        while 2<=i<0xff8:
            if i in seen:raise ValueError("Cadeia FAT inválida.")
            seen.add(i);offset=7168+(i-2)*1024
            if offset+1024>len(self.img):raise ValueError("Cluster fora da imagem.")
            out.append(self.img[offset:offset+1024]);i=fatget(self.fat,i)
        return b"".join(out)
    def get(self,*names):
        d=self.root
        for n in names:
            k=n83(n)
            e=next((d[i:i+32] for i in range(0,len(d)-31,32) if d[i:i+11]==k),None)
            if not e:raise ValueError(f"Ficheiro em falta no FreeDOS: {'/'.join(names)}")
            start,size=struct.unpack_from("<HI",e,26)
            d=self.chain(start)
            if not e[11]&16:d=d[:size]
        return d

@dataclass
class Entry:
    name:str
    file:bytes|None=None
    children:list=field(default_factory=list)
    first:int=0
    clusters:list=field(default_factory=list)

class Writer:
    def __init__(self,src):
        self.src=src;self.image=bytearray(BYTES);self.root=Entry("ROOT");self.next=2;self.links={}
        self.base=START*512;self.rootpos=self.base+(1+2*FATSECS)*512
        self.data=self.rootpos+ROOT_ENTRIES*32
    def add(self,path,data):
        cur=self.root
        for i,name in enumerate(path.split("/")):
            key=n83(name)
            old=next((x for x in cur.children if n83(x.name)==key),None)
            if i==len(path.split("/"))-1:
                if old:raise ValueError(f"Nome DOS duplicado: {path}")
                cur.children.append(Entry(name,data));return
            if old is None:
                old=Entry(name);cur.children.append(old)
            if old.file is not None:raise ValueError(f"Não é uma pasta: {path}")
            cur=old
    def allocate(self,e):
        if e is not self.root:
            size=len(e.file) if e.file is not None else (len(e.children)+3)*32
            n=(size+SPC*512-1)//(SPC*512)
            e.clusters=list(range(self.next,self.next+n));self.next+=n
            if e.clusters:
                if self.data+(self.next-2)*SPC*512>BYTES:raise ValueError("As aplicações excedem o espaço do HD20.")
                e.first=e.clusters[0]
                for i,c in enumerate(e.clusters):self.links[c]=e.clusters[i+1] if i+1<len(e.clusters) else 0xfff
        for child in e.children:self.allocate(child)
    @staticmethod
    def record(name,attr,first,size):
        out=bytearray(32);out[:11]=name;out[11]=attr
        struct.pack_into("<HHHI",out,22,0,0x5421,first,size)
        return out
    def materialize(self,e,parent=None):
        if e.file is None:
            data=bytearray()
            if parent:
                data+=self.record(b".          ",16,e.first,0)
                data+=self.record(b"..         ",16,parent.first,0)
            for x in e.children:
                data+=self.record(n83(x.name),16 if x.file is None else 0x20,x.first,len(x.file or b""))
        else:data=e.file
        if e is self.root:
            if len(data)>ROOT_ENTRIES*32:raise ValueError("Raiz FAT12 cheia.")
            self.image[self.rootpos:self.rootpos+len(data)]=data
        elif e.clusters:
            start=self.data+(e.first-2)*SPC*512
            self.image[start:start+len(data)]=data
        for x in e.children:self.materialize(x,e)
    def finish(self):
        def chs(lba):
            c,r=divmod(lba,H*S);h,s=divmod(r,S)
            return bytes((h,(s+1)|(((c>>8)&3)<<6),c&255))
        sectors=C*H*S
        mbr=BOOT.read_bytes()
        if len(mbr)!=446:raise ValueError("MBR inválido.")
        self.image[:446]=mbr
        self.image[446:462]=b"\x80"+chs(START)+b"\x01"+chs(sectors-1)+struct.pack("<II",START,sectors-START)
        self.image[510:512]=b"\x55\xaa"
        v=bytearray(self.src[:512])
        struct.pack_into("<HBHBHHBHHHII",v,11,512,SPC,1,2,ROOT_ENTRIES,sectors-START,0xf8,FATSECS,S,H,START,0)
        v[36]=0x80;v[43:54]=b"EUROXT HD20"
        self.image[self.base:self.base+512]=v
        self.allocate(self.root);self.materialize(self.root)
        fat=bytearray(FATSECS*512);fat[:3]=b"\xf8\xff\xff"
        for c,n in self.links.items():
            pos=c*3//2
            old=int.from_bytes(fat[pos:pos+2],"little")
            val=(old&15)|(n<<4) if c&1 else (old&0xf000)|n
            fat[pos:pos+2]=val.to_bytes(2,"little")
        for i in range(2):
            pos=self.base+(1+i*FATSECS)*512
            self.image[pos:pos+len(fat)]=fat
        return self.image

SKY_SHA={"dcd4d131be8b6013207903ac3767be773773a2c83a9cdeada5606891912a1c7c","b0c07c19eb6f23c9ce3eedbda24ae72dc69d2456eb2814ac659fda11cf4c15de"}
def read_fd(path):
    if path.suffix.lower()==".zip":
        with zipfile.ZipFile(path) as a:
            name=next((x for x in a.namelist() if x.lower()=="720k/x86boot.img"),None)
            if not name or a.getinfo(name).file_size!=737280:raise ValueError("Não encontrei 720k/x86BOOT.img no ZIP.")
            return a.read(name)
    if path.stat().st_size!=737280:raise ValueError("É necessário o x86BOOT.img de 720 KiB.")
    return path.read_bytes()

def sky_files(path):
    if path.stat().st_size>500_000 or hashlib.sha256(path.read_bytes()).hexdigest() not in SKY_SHA:
        raise ValueError("O arquivo não corresponde a skyglb36.zip do SimTel ou Garbo.")
    with zipfile.ZipFile(path) as z:
        return [(n,z.read(n)) for n in z.namelist()]

def make(img,app_folder,skyzip=None,*,components=None):
    if components is None:
        if hashlib.sha256(img).hexdigest()!=EXPECTED:raise ValueError("A imagem não corresponde a 720k/x86BOOT.img oficial do FreeDOS 1.4.")
        src=FatReader(img)
        components=(src.get("KERNEL.SYS"),src.get("FREEDOS","BIN","COMMAND.COM"))
    w=Writer(img)
    w.add("KERNEL.SYS",components[0])
    w.add("COMMAND.COM",components[1])
    w.add("FDCONFIG.SYS",b"LASTDRIVE=Z\r\nBUFFERS=20\r\nFILES=40\r\nSHELL=C:\\COMMAND.COM /P\r\n")
    startup=b"@ECHO OFF\r\nPROMPT $P$G\r\nECHO EURO XT HD20 - FreeDOS 1.4\r\n"
    if all((bool(skyzip) if a=="SKYGLOBE" else bool(app_folder and (app_folder/a).is_dir())) for a in APPS):
        startup+=b"ECHO WORKS   DERIVE   QBASIC   SKY C (CGA) / SKY H (Hercules)\r\n"
    startup+=b"ECHO Escreve MENU para ver o catalogo.\r\n"
    w.add("FDAUTO.BAT",startup)
    w.add("AUTOEXEC.BAT",b"@CALL C:\\FDAUTO.BAT\r\n")
    menu=["@ECHO OFF","ECHO EURO XT - CATALOGO DE APLICACOES"]
    for k in APPS:
        a=app_folder/k if app_folder else None
        files=list(sorted(p for p in a.rglob("*") if p.is_file() and not p.is_symlink())) if a and a.is_dir() else []
        archive=sky_files(skyzip) if skyzip and k=="SKYGLOBE" else []
        if files and archive:raise ValueError("Usa o ZIP SkyGlobe ou a pasta SKYGLOBE, não ambos.")
        if not (files or archive):w.add("APPS/"+k+"/LEIAME.TXT",b"Pasta reservada. Adicione a sua copia autorizada.\r\n")
        for n,b in archive:w.add("APPS/"+k+"/"+n,b)
        for f in files:
            if f.stat().st_size>BYTES:raise ValueError(f"Ficheiro demasiado grande: {f.name}")
            w.add("APPS/"+k+"/"+f.relative_to(a).as_posix(),f.read_bytes())
        menu.append(f"ECHO {k} - C:\\APPS\\{k} - {'ficheiros presentes; confirma pelo DIR' if files or archive else 'aguarda ficheiros'}")
    shortcuts={"WORKS":("WORKS","WORKS.EXE","MSWORKS.EXE"),
               "SKYGLOBE":("SKY","SKYGLOBE.EXE"),
               "DERIVE":("DERIVE","DERIVE.EXE"),
               "QBASIC":("QBASIC","QBASIC.EXE")}
    for d, (short,*executables) in shortcuts.items():
        b=["@ECHO OFF","C:",f"CD \\APPS\\{d}"]
        for i,exe in enumerate(executables):
            b.append(f"IF EXIST {exe} GOTO RUN{i}")
        b+=["ECHO Ficheiro executavel ainda nao presente.","GOTO DONE"]
        for i,exe in enumerate(executables):
            b += [f":RUN{i}", f"{exe} %1 %2 %3", "GOTO DONE"]
        b += [":DONE","CD \\"]
        w.add(short+".BAT",("\r\n".join(b)+"\r\n").encode("ascii"))
        menu.append(f"ECHO Atalho: {short}")
    w.add("MENU.BAT",("\r\n".join(menu)+"\r\n").encode("ascii"))
    return w.finish()

def assist():
    import tkinter as tk
    from tkinter import filedialog,messagebox
    w=tk.Tk();w.withdraw()
    try:
        path=filedialog.askopenfilename(parent=w,title="Escolher ZIP FreeDOS 1.4 Floppy Edition ou 720k/x86BOOT.img")
        if not path:return
        folder=(filedialog.askdirectory(parent=w,title="Pasta com subpastas WORKS/SKYGLOBE/DERIVE/QBASIC")
                if messagebox.askyesno("Aplicações","Queres importar ficheiros próprios de aplicações?",parent=w) else "")
        sky=(filedialog.askopenfilename(parent=w,title="Escolher skyglb36.zip")
             if messagebox.askyesno("SkyGlobe","Tens o ZIP shareware original do SkyGlobe para adicionar?",parent=w) else "")
        dest=filedialog.asksaveasfilename(parent=w,title="Nome novo para o HD20",defaultextension=".img",initialfile="EuroXT_HD20.img")
        if not dest:return
        data=make(read_fd(Path(path)),Path(folder) if folder else None,Path(sky) if sky else None)
        with Path(dest).open("xb") as f:f.write(data)
        messagebox.showinfo("HD20 pronto",f"Imagem criada: {dest}",parent=w)
    except (OSError,ValueError,zipfile.BadZipFile) as e:
        messagebox.showerror("HD20",str(e),parent=w)
    finally:w.destroy()

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("freedos720",type=Path,nargs="?");p.add_argument("output",type=Path,nargs="?")
    p.add_argument("--apps-root",type=Path);p.add_argument("--skyglobe",type=Path);p.add_argument("--assistente",action="store_true")
    o=p.parse_args()
    if o.assistente:assist();return
    if not (o.freedos720 and o.output):p.error("Indica o FreeDOS e o nome novo da imagem.")
    try:
        if o.apps_root and not o.apps_root.is_dir():raise ValueError("A pasta de aplicações não existe.")
        image=make(read_fd(o.freedos720),o.apps_root,o.skyglobe)
        with o.output.open("xb") as f:f.write(image)
        print(f"HD20 criado: {o.output} ({len(image)} bytes)")
    except (OSError,ValueError,zipfile.BadZipFile) as e:p.exit(1,f"Erro: {e}\n")
if __name__=="__main__":main()
