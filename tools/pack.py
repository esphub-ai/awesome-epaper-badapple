"""Encode 1-bit 320x180 PMV1 from a local video, using FFmpeg and Python 3."""
import argparse, struct, subprocess, zlib
from pathlib import Path

def xor(a, b):
    return (int.from_bytes(a,'little') ^ int.from_bytes(b,'little')).to_bytes(len(a),'little')

def encode(frames, fps, path):
    prev = bytes(7200)
    count = 0
    result = bytearray()
    for frame in frames:
        if len(frame)!=7200 or count>=54000:
            raise ValueError('invalid frame size or clip too long')
        payload = b''
        if frame!=prev:
            choices = (frame, xor(frame,prev), xor(frame,bytes(40)+frame[:-40]))
            payload = min((bytes([i])+zlib.compress(data,6) for i,data in enumerate(choices)),key=len)
        result += struct.pack('<H',len(payload))+payload
        prev = frame
        count+=1
    if not count or not 1<=fps<=30:
        raise ValueError('no frames or invalid fps')
    Path(path).write_bytes(struct.pack('<4sII', b'PMV1',fps,count)+result)
    print(f'{path}: {count} frames, {fps} fps, {count/fps:.2f} s, {len(result)+12:,} bytes')

def read_video(src,fps):
    filters=f"fps={fps},scale=320:180:force_original_aspect_ratio=decrease:flags=area,pad=320:180:(ow-iw)/2:(oh-ih)/2:black,format=gray,lut=y='if(lt(val,128),0,255)',format=monow"
    cmd=['ffmpeg','-nostdin','-v','error','-i',str(src),'-an','-vf',filters,'-pix_fmt','monow','-f','rawvideo','-']
    with subprocess.Popen(cmd,stdout=subprocess.PIPE) as p:
        while frame:=p.stdout.read(7200):
            yield frame
        if p.wait(): raise ValueError('ffmpeg conversion failed')

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('source',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--fps',type=int,choices=range(1,31),default=30)
    a=parser.parse_args()
    if a.source.resolve()==a.output.resolve(): parser.error('choose a different output path')
    encode(read_video(a.source,a.fps),a.fps,a.output)
