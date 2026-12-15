"""Build a private native XUI sidecar from the verified disc; never edit assets."""
from copy import deepcopy
import argparse
import hashlib
import json
from pathlib import Path
import tempfile
import sys

sys.dont_write_bytecode = True
from xui_format import edit, xur, xus, xzp

ROOT = Path(__file__).resolve().parents[1]
SOURCE_SHA256 = '9ca02bfedd706fce30197156edeb7aeea6751f0cdd6c111fac56ef020ae5f95d'
PAGES = {'DisplayOptions.xur': ('DisplayOptions','Graphics'),
         'audio.xur': ('AudioOptions','Audio'),
         'controllerOptions.xur': ('controllerOptions','Controls')}
COMMAND_IDS = ['pcRow0','pcRow1','pcRow2','pcRow3','pcPrevious','pcNext','pcApply','pcReset']
SOURCES = json.loads((Path(__file__).with_name('native_menu_sources.json')).read_text())
ROOT_LABELS = {'displaySetup':'Graphics','audioSetup':'Audio','controllerSettings':'Controls'}
SAVE_TEXT = {'auto_save_game':'AutoSave/XuiText1', 'savingSaveGame':'savingSaveGame/waitText'}



def properties(editor, node, **values):
    for name, value in values.items():
        editor.set_property(node, name, value)


def clean(value):
    """Compare semantic records without source-file byte locations."""
    if isinstance(value, dict):
        return {k: clean(v) for k, v in value.items() if k not in ('offset', 'size')}
    if isinstance(value, list):
        return [clean(v) for v in value]
    return value


def import_button(editor, parent, template, source_timeline, ident):
    # Only verified leaf controls are imported between tables. No geometry/child-table
    # relocation is inferred; all typed properties are interned in the new file.
    assert template['class'] in ('XuiNavButton','XuiCommonList') and not template['children']
    assert not template['timelines'] and not template['named_frames']
    node = deepcopy(template)
    node['class_index'] = editor.intern(node['class'])
    node['properties'] = [editor.make_property(p['name'], p['type'], p['value']) for p in node['properties']]
    edit.rebuild_groups(node)
    properties(editor, node, Id=ident)
    if node['class']=='XuiNavButton': properties(editor,node,PressPath='')
    parent['children'].append(node)
    parent['flags'] |= 2 | 4
    timeline = deepcopy(source_timeline)
    timeline['target'] = ident
    timeline['target_index'] = editor.intern(ident)
    for key in timeline['keyframes']:
        key['properties'] = [editor.make_property(p['name'], p['type'], p['value']) for p in key['properties']]
    parent['timelines'].append(timeline)
    return node


def change(editor, owner, node, name, transform):
    """Apply a geometry/nav edit to the static value AND every native key."""
    found = next((p for p in node['properties'] if p['name'] == name), None)
    if found:
        editor.set_property(node, name, transform(found['value']))
    for timeline in owner['timelines']:
        if timeline['target'] == node['id']:
            for key in timeline['keyframes']:
                for i, prop in enumerate(key['properties']):
                    if prop['name'] == name:
                        key['properties'][i] = editor.make_property(name, prop['type'], transform(prop['value']))


def move(editor, owner, node, dx, dy):
    change(editor, owner, node, 'Position', lambda v: [v[0]+dx,v[1]+dy,v[2]])


def animated(editor, owner, node, **values):
    for name,value in values.items():
        change(editor,owner,node,name,lambda old,v=value:v)
        editor.set_property(node,name,value)


def label(editor, page, title, ident, text, y, height, x=760., width=420.):
    node=editor.clone(title,page,ident)
    properties(editor,node,Text=text,Visual='XuiLabel',PointSize=16.,
               Position=[x,y,0.],Width=width,Height=height,Enabled=False,UnfocusedInput=False)
    for timeline in editor.clone_timelines(page,title,node):
        keep=[i for i,d in enumerate(timeline['definitions']) if d['name']=='Opacity']
        timeline['definitions']=[timeline['definitions'][i] for i in keep]
        for key in timeline['keyframes']:
            key['properties']=[key['properties'][i] for i in keep]
    return node


def category_scene(data, filename, template, timeline, list_template=None):
    if filename=='controllerOptions.xur':
        return controls_scene(data,template,timeline,list_template)
    editor=edit.Editor.parse(data)
    name,heading=PAGES[filename]
    page=editor.find(name)
    title=editor.find(name+'/pageTitle')
    properties(editor,title,Text=heading)
    dx,dy=(-220.,-200.) if filename=='DisplayOptions.xur' else (-220.,-70.)
    background='background2' if filename=='DisplayOptions.xur' else 'background1'
    for node in list(page['children']):
        if node['id'] not in ('pageTitle',background,'footer','XuiBackButton1'):
            move(editor,page,node,dx,dy)
    pos=edit.property_value(title,'Position')
    move(editor,page,title,126.-pos[0],80.-pos[1])
    bg=editor.find(name+'/'+background)
    # Shift the native collapsed/expanded positions together; retain scale,
    # keyframes, easing and the original transition duration.
    final_y=324. if filename=='DisplayOptions.xur' else 179.5
    move(editor,page,bg,107.-edit.property_value(bg,'Position')[0],65.-final_y)
    animated(editor,page,bg,Width=1088.,Height=500.)
    for node in page['children']:
        if node['id'].endswith('-background'):
            # Graphics tracks sit farther right than Audio. The skin ends 69px
            # inside its control, so align both bounds 8px before the PC column.
            width=760.-8.-edit.property_value(node,'Position')[0] if filename=='DisplayOptions.xur' else 535.
            animated(editor,page,node,Width=width)
    last='reset_button'
    first='preset' if filename=='DisplayOptions.xur' else 'musicSlider'
    # Retain native default focus. Down from the last original row reaches the
    # added rows; Right also connects the two columns without replacing actions.
    animated(editor,page,editor.find(name+'/'+last),NavDown='pcRow0',NavRight='pcRow0')
    animated(editor,page,editor.find(name+'/'+first),NavUp='pcApply')
    for node in page['children']:
        if node['id'] in ('preset','brightnessSlider','HUDSlider','musicSlider','voiceOverSlider',
                          'speakerChoices','subtitleChoices','jukebox_button'):
            animated(editor,page,node,NavRight='pcRow0')

    for i,ident in enumerate(COMMAND_IDS):
        button=import_button(editor,page,template,timeline,ident)
        x,y,width=(760.,150.+42.*i,420.) if i<4 else (760.+220.*(i%2),318.+42.*((i-4)//2),200.)
        text={'pcPrevious':'Previous','pcNext':'Next','pcApply':'Apply',
              'pcReset':'Defaults' if filename=='controllerOptions.xur' else 'Discard'}.get(ident,' ')
        properties(editor,button,Text=text,Position=[x,y,0.],Width=width,Height=35.,
                   NavLeft=last,NavRight=last)
    links={'pcRow0':(last,'pcRow1'),'pcRow1':('pcRow0','pcRow2'),
           'pcRow2':('pcRow1','pcRow3'),'pcRow3':('pcRow2','pcPrevious'),
           'pcPrevious':('pcRow3','pcApply'),'pcNext':('pcRow3','pcReset'),
           'pcApply':('pcPrevious',first),'pcReset':('pcNext',first)}
    for ident,(up,down) in links.items():
        properties(editor,editor.find(name+'/'+ident),NavUp=up,NavDown=down)
    for a,b in [('pcPrevious','pcNext'),('pcApply','pcReset')]:
        properties(editor,editor.find(name+'/'+a),NavRight=b)
        properties(editor,editor.find(name+'/'+b),NavLeft=a)
    if filename=='audio.xur':
        # Audio has one added setting and no pagination. Keep handles for the
        # shared publisher, but never expose empty/disabled focus stops.
        for ident in ('pcRow1','pcRow2','pcRow3','pcPrevious','pcNext'):
            properties(editor,editor.find(name+'/'+ident),Show=False,Enabled=False)
        properties(editor,editor.find(name+'/pcRow0'),NavDown='pcApply')
        properties(editor,editor.find(name+'/pcApply'),NavUp='pcRow0')
        properties(editor,editor.find(name+'/pcReset'),NavUp='pcRow0')
    label(editor,page,title,'pcCategory','',112.,32.)
    label(editor,page,title,'pcStatus','',410.,138.)
    return editor.finish()


def controls_scene(data, template, timeline, list_template):
    editor=edit.Editor.parse(data)
    page=editor.find('controllerOptions');title=editor.find('controllerOptions/pageTitle')
    properties(editor,title,Text='Controls')
    # Native constructor and update helpers still dereference these wrappers.
    # Preserve complete subtrees; hide their parents so descendant Show changes
    # cannot expose the obsolete controller diagram or settings.
    for ident in ('vibration','invert','layout','XuiTabScene1'):
        animated(editor,page,editor.find('controllerOptions/'+ident),Show=False,Enabled=False,UnfocusedInput=False)
    properties(editor,page,DefaultFocus='pcControlsList')
    animated(editor,page,editor.find('controllerOptions/footer'),NavUp='pcApply',NavDown='pcControlsList')
    control=import_button(editor,page,list_template,timeline,'pcControlsList')
    properties(editor,control,Visual='pcControlsListStyle',Position=[180.,112.,0.],Width=920.,Height=326.,
               Wrap=False,NavUp='pcApply',NavDown='pcApply',NavLeft='',NavRight='',
               ItemsText=''.join(f'Control {i+1}\r\n' for i in range(29)),ItemsImage='',ItemsNavPath='')
    for i,ident in enumerate(('pcApply','pcReset')):
        node=import_button(editor,page,template,timeline,ident)
        other='pcReset' if i==0 else 'pcApply'
        properties(editor,node,Text='Apply' if i==0 else 'Defaults',Position=[180.+480.*i,470.,0.],
                   Width=440.,Height=35.,NavUp='pcControlsList',NavDown='pcControlsList',NavLeft=other,NavRight=other)
    label(editor,page,title,'pcStatus','',510.,56.,180.,920.)
    return editor.finish()


def controls_list_style(data):
    editor=edit.Editor.parse(data)
    source=editor.find('XuiList')
    visual=editor.clone(source,editor.scene.root,'pcControlsListStyle')
    # Keep the native vertical list template and anchors. Native list setup
    # clears vertical anchor bits for Layout0, preserving the 38px row height.
    # (326px viewport - 22px row origin) / 38px = eight complete rows.
    for node in visual['children']:
        if node['class']=='XuiListItem':
            properties(editor,node,Position=[8.,22.,0.],Width=250.,Height=38.,
                       Visual='new-subMenuButton1',Checkable=False)
        elif node['id']=='control_ScrollUp':
            properties(editor,node,Position=[226.,2.,0.],Width=32.,Height=18.)
        elif node['id']=='control_ScrollDown':
            properties(editor,node,Position=[226.,100.,0.],Width=32.,Height=18.)
    return editor.finish()


def root_menu(data):
    editor=edit.Editor.parse(data)
    tab=editor.find('Menu/Menu/Tab1')
    order=['displaySetup','audioSetup','controllerSettings','gameCredits']
    properties(editor,tab,DefaultFocus=order[0])
    for i,ident in enumerate(order):
        node=editor.find('Menu/Menu/Tab1/'+ident)
        old=edit.property_value(node,'Position')
        move(editor,tab,node,259.-old[0],372.6+38.*i-old[1])
        animated(editor,tab,node,NavUp=order[i-1],NavDown=order[(i+1)%len(order)])
        if ident in ROOT_LABELS: properties(editor,node,Text=ROOT_LABELS[ident])
    live=editor.find('Menu/Menu/Tab1/liveSetup')
    animated(editor,tab,live,Show=False,Enabled=False,UnfocusedInput=False,Opacity=0.)
    animated(editor,tab,editor.find('Menu/Menu/Tab1/optionsButton'),NavUp=order[-1],NavDown=order[0])
    return editor.finish()


def save_notice(data, scene, localized):
    # English overrides and the fallback scenes use different punctuation.
    path=SAVE_TEXT[scene]
    if localized:
        records=xus.parse(data)
        key=path.replace('/','.')+'.Text'
        text,=(r['value'] for r in records if r['path']==key)
    else:
        editor=edit.Editor.parse(data)
        node=editor.find(path)
        text=edit.property_value(node,'Text')
    if text.count('your console')!=1:
        raise ValueError('unexpected save notice in '+scene)
    text=text.replace('your console','your PC')
    if localized:
        return edit.set_localized(records,key,text)
    editor.set_property(node,'Text',text)
    return editor.finish()


def localize(data, filename):
    records=xus.parse(data)
    if filename=='menuHud_3.xus':
        for ident,text in ROOT_LABELS.items():
            edit.set_localized(records,'Menu.Menu.Tab1.'+ident+'.Text',text)
    else:
        root,heading=PAGES[filename[:-1]+'r']
        edit.set_localized(records,root+'.pageTitle.Text',heading)
    return xus.build(records)


def build_package(original, relative, template, timeline, list_template=None):
    expected=SOURCES[relative]
    if len(original)!=expected['size'] or hashlib.sha256(original).hexdigest()!=expected['sha256']:
        raise ValueError('unsupported source size/SHA256: '+relative)
    entries=xzp.parse(original); output=[]; changed=[]
    for entry in entries:
        data=entry.data
        scene,_,ext=entry.name.rpartition('.')
        if scene in SAVE_TEXT and ext=='xur' and relative.startswith('XUIFrontEnd/'):
            data=save_notice(data,scene,False)
        elif scene in SAVE_TEXT and ext=='xus' and relative=='Local/en-US/XUIFrontEnd/Scene.xzp':
            data=save_notice(data,scene,True)
        elif relative=='XUIFrontEnd/Scene.xzp' and entry.name in PAGES:
            data=category_scene(data,entry.name,template,timeline,list_template)
        elif relative=='XUIFrontEnd/Scene.xzp' and entry.name=='skin_default.xur':
            data=controls_list_style(data)
        elif entry.name=='menuHud_3.xur': data=root_menu(data)
        elif relative.startswith('Local/') and entry.name in [n[:-1]+'s' for n in PAGES]+['menuHud_3.xus']:
            data=localize(data,entry.name)
        if data!=entry.data: changed.append(entry.name)
        output.append(xzp.Entry(entry.name,data))
    package=xzp.build(output)
    assert xzp.build(xzp.parse(package))==package
    return package,dict(path=relative,source_sha256=expected['sha256'],size=len(package),
        sha1=hashlib.sha1(package).hexdigest(),sha256=hashlib.sha256(package).hexdigest(),
        changed_entries=changed,preserved_entries=len(entries)-len(changed),added_entries=[])


def scene_templates(scene):
    entries=xzp.parse(scene)
    editor=edit.Editor.parse(xzp.get(entries,'DisplayOptions.xur'))
    template=editor.find('DisplayOptions/reset_button')
    timeline=next(t for t in editor.find('DisplayOptions')['timelines'] if t['target']=='reset_button')
    jukebox=edit.Editor.parse(xzp.get(entries,'jukebox.xur'))
    return template,timeline,jukebox.find('jukebox/playlist')


def build_all(asset_root=ROOT/'assets'):
    inputs={}
    for relative,expected in SOURCES.items():
        path=(asset_root/relative).resolve()
        if not path.is_relative_to(asset_root.resolve()): raise ValueError('source path escapes asset root')
        data=path.read_bytes()
        if len(data)!=expected['size'] or hashlib.sha256(data).hexdigest()!=expected['sha256']:
            raise ValueError('unsupported source size/SHA256: '+relative)
        inputs[relative]=data
    template,timeline,list_template=scene_templates(inputs['XUIFrontEnd/Scene.xzp'])
    packages={}; manifest=[]
    for relative,original in inputs.items():
        package,record=build_package(original,relative,template,timeline,list_template)
        packages[relative]=package; manifest.append(record)
    return inputs,packages,manifest


def write_file(path, data):
    path.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent,delete=False) as stream:
        temporary=Path(stream.name); stream.write(data)
    try: temporary.replace(path)
    finally: temporary.unlink(missing_ok=True)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=ROOT/'out/xui/native-options')
    args=parser.parse_args(); output=args.output.resolve()
    if not output.is_relative_to((ROOT/'out').resolve()):
        parser.error('derived assets must stay beneath this workspace out/ directory')
    inputs,packages,manifest=build_all()
    allowed=set(packages)|{'manifest.json'}
    if output.exists():
        for entry in output.rglob('*'):
            if entry.is_symlink() or (entry.is_file() and entry.relative_to(output).as_posix() not in allowed):
                raise ValueError('unexpected old/linked output; use a clean private output directory: '+str(entry))
    for relative,data in packages.items(): write_file(output/relative,data)
    write_file(output/'manifest.json',(json.dumps(manifest,indent=2)+'\n').encode())
    for relative,original in inputs.items(): assert (ROOT/'assets'/relative).read_bytes()==original
    print(json.dumps(manifest,indent=2))


if __name__=='__main__': main()


