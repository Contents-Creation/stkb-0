# 設定画面(stkb-0_config.html)に、Noto Sans JP を埋め込み直す道具
#
# 画面で使っている文字だけを取り出した書体(woff2)を作り、HTMLの
# /* FONT-BEGIN */ 〜 /* FONT-END */ の間に入れ替える。
# 文章を書き換えて、新しい漢字などを足したときに実行する(足した文字が
# 書体に無いと、その文字だけパソコンの標準の書体で表示される)。
#
# 使い方(fontTools と brotli が必要: python -m pip install fonttools brotli):
#   python stkb-0_font-subset.py NotoSansJP[wght].ttf
# 書体は https://github.com/google/fonts/tree/main/ofl/notosansjp から
# (SIL Open Font License 1.1。HTMLの中に埋め込んで配ってよい)
import sys, base64, io, re, os
from fontTools.ttLib import TTFont
from fontTools import subset
from fontTools.varLib import instancer

HERE = os.path.dirname(os.path.abspath(__file__))
HTML = os.path.join(HERE, 'stkb-0_config.html')
src = sys.argv[1]

text = open(HTML, encoding='utf-8').read()
body = re.sub(r'/\* FONT-BEGIN \*/.*?/\* FONT-END \*/', '', text, flags=re.S)
chars = set(body)
chars |= {chr(c) for c in range(0x20, 0x7F)}            # 英数字・記号
chars |= {chr(c) for c in range(0x3041, 0x3097)}        # ひらがな
chars |= {chr(c) for c in range(0x30A1, 0x30FB)}        # カタカナ
chars |= set('、。・ー「」『』（）！？：／〜…＋−×←→↑↓■●✓¥')
chars = {c for c in chars if ord(c) >= 0x20}

f = TTFont(src)
opts = subset.Options()
opts.flavor = 'woff2'
opts.layout_features = ['*']
opts.name_IDs = ['*']
opts.notdef_outline = True
sub = subset.Subsetter(opts)
sub.populate(text=''.join(chars))
sub.subset(f)
f = instancer.instantiateVariableFont(f, {'wght': (400, 700)})  # 使う太さだけ
buf = io.BytesIO()
f.flavor = 'woff2'
f.save(buf)
b64 = base64.b64encode(buf.getvalue()).decode()

face = ('/* FONT-BEGIN */\n'
        '    /* Noto Sans JP: (c) 2014-2021 Adobe (http://www.adobe.com/), with Reserved Font Name \'Source\'. SIL Open Font License 1.1 (https://openfontlicense.org)。書体の中にも著作権表示とライセンスの記載を残してある。画面で使う文字だけを埋め込み。stkb-0_font-subset.py で作り直す */\n'
        '    @font-face { font-family: "STKB Noto Sans JP"; font-weight: 400 700; font-display: swap; '
        'src: url(data:font/woff2;base64,' + b64 + ') format("woff2"); }\n'
        '    /* FONT-END */')
if '/* FONT-BEGIN */' in text:
    text = re.sub(r'/\* FONT-BEGIN \*/.*?/\* FONT-END \*/', lambda m: face, text, count=1, flags=re.S)
else:
    text = text.replace('<style>', '<style>\n    ' + face, 1)
open(HTML, 'w', encoding='utf-8', newline='\n').write(text)
print('文字数', len(chars), '書体', len(buf.getvalue()), 'バイト')
