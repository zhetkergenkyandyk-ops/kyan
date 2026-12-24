# Озвучка: piper-голоса. Русские — через piper-tts (espeak), украинский — посимвольная модель напрямую через onnxruntime.
import json,unicodedata,numpy as np
class Uk:
    def __init__(s,d):
        import onnxruntime as ort
        s.c=json.load(open(f'{d}/uk_UA-ukrainian_tts-medium.onnx.json')); s.m=s.c['phoneme_id_map']; o=ort.SessionOptions(); o.intra_op_num_threads=2; s.s=ort.InferenceSession(f'{d}/uk_UA-ukrainian_tts-medium.onnx',o,providers=['CPUExecutionProvider']); s.names=[i.name for i in s.s.get_inputs()]; s.sample_rate=s.c['audio']['sample_rate']
    def generate(s,txt,sid=0,speed=1.):
        ids=list(s.m['^'])+list(s.m['_'])
        for ch in unicodedata.normalize('NFD',txt.lower()):
            if ch in s.m: ids+=s.m[ch]+s.m['_']
        ids+=s.m['$']; f=dict(input=np.array([ids],np.int64),input_lengths=np.array([len(ids)],np.int64),scales=np.array([.62,1/speed,.75],np.float32))
        if 'sid' in s.names: f['sid']=np.array([sid],np.int64)
        class A: pass
        a=A(); a.samples=s.s.run(None,f)[0].reshape(-1); a.sample_rate=s.sample_rate; return a
class Ru:
    def __init__(s,f):
        from piper import PiperVoice
        s.v=PiperVoice.load(f); s.sample_rate=s.v.config.sample_rate
    def generate(s,txt,sid=0,speed=1.):
        from piper import SynthesisConfig
        class A: pass
        a=A(); P=[c.audio_float_array for c in s.v.synthesize(txt,SynthesisConfig(length_scale=1/speed,noise_scale=.67,noise_w_scale=.8))]; g=np.zeros(int(.16*s.sample_rate)); a.samples=np.concatenate([y for p in P for y in (p,g)]) ; a.sample_rate=s.sample_rate; return a
def ru(T,n): return Ru(f'{T}/vits-piper-ru_RU-{n}-medium/ru_RU-{n}-medium.onnx')
def uk(T): return Uk(f'{T}/vits-piper-uk_UA-ukrainian_tts-medium')
