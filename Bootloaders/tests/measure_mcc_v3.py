# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
"""Reproduce build-only GA002 MCC size bounds; does not change either loader."""
import argparse
import ast
import copy
from decimal import Decimal,ROUND_CEILING
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import urllib.request
import xml.etree.ElementTree as ET
import zipfile

ROOT=Path(__file__).resolve().parents[1]
FIXTURE=Path(__file__).with_name('mcc_probe')
LAB_REV='637bed8feb59d81185c99d9500f5db22aee2553e'
HOST_REV='d47b130df6e9ffc46a9d5aa4fe876293f092579a'
BASE='https://ww1.microchip.com/downloads/aemDocuments/documents/MCU16/ProductDocuments/SoftwareLibraries/Firmware/'
ASSETS={
    'labs.zip':('https://codeload.github.com/microchip-pic-avr-examples/bootloader16-microchip-university-labs/zip/'+LAB_REV,'c7942c86e592e19ba0f1203d77bdbd6b7553fb954fd9d2ae2ef104965a03e59a'),
    'bootloader16bit-1.26.1.mc3lib':(BASE+'bootloader16bit-1.26.1.mc3lib','c65b2750294237863583c244a6ed587758423dc6f070b7dbb0c537704f6c2744'),
    'pic24-dspic33-pic32mm-1.171.5.mc3lib':(BASE+'pic24-dspic33-pic32mm-1.171.5.mc3lib','d3005a46e33da3597099785743a98342ee8e5436257a570e8cb3008a0d460c1b'),
    'mcbootflash.zip':('https://codeload.github.com/bessman/mcbootflash/zip/'+HOST_REV,'0f2dbbf8522a08a2d63a14071cc746d457b9972c9c4357bd6e901f1e07b4d9e5')}
CASES=[('default256',256,['checksum'],False,False,[]),
       ('small16',16,['read','checksum'],False,False,[]),
       ('gc16',16,['read','checksum'],True,False,[]),
       ('split16',16,['read','checksum'],True,True,[]),
       ('inline16',16,['read','checksum'],True,True,[]),
       ('near16',16,['read','checksum'],True,True,['-msmall-data']),
       ('size16',16,['read','checksum'],True,True,['-msmall-data','-Os']),
       ('checksum256',256,[],False,False,[])]


def sha(data): return hashlib.sha256(data).hexdigest()
def save(path,data): path.write_text(json.dumps(data,indent=2)+'\n',encoding='utf-8')


def read_asset(cache,name):
    url,expected=ASSETS[name];path=cache/name
    if not path.exists():
        request=urllib.request.Request(url,headers={'User-Agent':'BusPirate-MCC-size-probe'})
        data=urllib.request.urlopen(request,timeout=120).read()
        if sha(data)!=expected:raise ValueError('download hash mismatch: '+name)
        path.write_bytes(data)
    data=path.read_bytes()
    if sha(data)!=expected:raise ValueError('cache hash mismatch: '+name)
    return zipfile.ZipFile(io.BytesIO(data))


def materialize(archive,name,target):
    target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(archive.read(name))


def run(command,log,allow_failure=False):
    result=subprocess.run([str(x) for x in command],capture_output=True,text=True,encoding='utf-8',errors='replace')
    log.write_text(result.stdout+result.stderr,encoding='utf-8')
    if result.returncode and not allow_failure:raise RuntimeError('command failed; see '+str(log))
    return result


def parse_map(text):
    program=re.search(r'"program" Memory\s+\[Origin = 0x([0-9a-f]+), Length = 0x([0-9a-f]+)\]',text)
    physical=re.search(r'Total "program" memory used \(bytes\):\s+0x[0-9a-f]+\s+\((\d+)\)',text)
    ram=re.search(r'Total "data" memory used \(bytes\):\s+0x[0-9a-f]+\s+\((\d+)\)',text)
    if not (program and physical and ram):raise ValueError('incomplete XC16 map')
    size=int(physical[1])
    if size%3:raise ValueError('physical byte count is not whole PIC24 instructions')
    summary=text[program.start():text.index('"data" Memory',program.start())]
    sections=[{'name':name,'address':int(address,16),'pc_units':int(pc,16),'physical_bytes':int(byte,16)}
              for name,address,pc,byte in re.findall(r'(?m)^(\.[\w.]+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)',summary)]
    if sum(s['pc_units'] for s in sections)!=size//3*2:raise ValueError('map section total disagrees with reported size')
    origin=int(program[1],16)
    return {'origin':origin,'capacity_pc':int(program[2],16),'pc_units':size//3*2,'physical_bytes':size,
            'static_ram_bytes':int(ram[1]),'occupied_span_pc':max(s['address']+s['pc_units'] for s in sections)-origin,'sections':sections}


def allocation(pc,app_used_percent='96.7',app_low=0x200):
    capacity=0xA5FC
    def even(value):return int((value/2).to_integral_value(rounding=ROUND_CEILING))*2
    percent=Decimal(app_used_percent)
    used=even(Decimal(capacity)*percent/100)
    lower=even(Decimal(capacity)*(percent-Decimal('.05'))/100)
    upper=even(Decimal(capacity)*(percent+Decimal('.05'))/100)-2
    result=[]
    for pages in (1,2,3):
        budget=1024*pages-8;start=0xAC00-1024*pages;entry=start-4;app_capacity=entry-app_low
        result.append({'loader_pages':pages,'loader_start':start,'code_budget_pc':budget,'code_deficit_pc':max(0,pc-budget),
                       'code_headroom_pc':max(0,budget-pc),
                       'app_low':app_low,'app_entry':entry,'app_capacity_pc':app_capacity,'app_capacity_loss_pc':capacity-app_capacity,
                       'app_margin_estimate_pc':app_capacity-used,
                       'app_shrink_estimate_pc':max(0,used-app_capacity),
                       'app_shrink_estimate_range_pc':[max(0,lower-app_capacity),max(0,upper-app_capacity)],
                       'app_shrink_estimate_physical_bytes':max(0,used-app_capacity)*3//2,
                       'estimate_from_owner_rounded_percentage':True,'exact_app_shrink_requires_current_application_map':True,
                       'additional_board_reset_IVT_integration_cost_not_included':True,
                       'requires_app_repartition':pages!=1 or app_low!=0x200})
    return result


def prepare(args):
    out=args.output;out.mkdir(parents=True,exist_ok=True);args.cache.mkdir(parents=True,exist_ok=True)
    vendor=out/'vendor';vendor.mkdir(exist_ok=True)
    lab=read_asset(args.cache,'labs.zip');prefix='bootloader16-microchip-university-labs-'+LAB_REV+'/'
    license_text=lab.read(prefix+'LICENSE.txt').decode('utf-8-sig')
    lab_dir=vendor/'lab1'
    names=['boot_process.c','boot_process.h','boot_private.h','boot_config.h','com_adaptor_uart.c','com_adaptor.h','boot_verify_not_blank.c']
    for name in names:materialize(lab,prefix+'Lab1_Solution/boot.X/mcc_generated_files/boot/'+name,lab_dir/name)
    boot_archive=read_asset(args.cache,'bootloader16bit-1.26.1.mc3lib')
    materialize(boot_archive,'bootloader16bit-1.26.1/bootloader16bit-1.26.1.jar',vendor/'bootloader.jar')
    materialize(boot_archive,'bootloader16bit-1.26.1/bootloader16bit-deps/freemarker-2.3.23.jar',vendor/'freemarker.jar')
    firmware=vendor/'firmware';firmware.mkdir(exist_ok=True)
    with zipfile.ZipFile(vendor/'bootloader.jar') as jar:
        start='com/microchip/bootloader16/fw/'
        for name in jar.namelist():
            if name.startswith(start) and name.endswith('.ftl'):
                relative=Path(name[len(start):])
                if '..' in relative.parts:raise ValueError('unsafe template member')
                materialize(jar,name,firmware/relative)
    peripheral=read_asset(args.cache,'pic24-dspic33-pic32mm-1.171.5.mc3lib')
    materialize(peripheral,'pic24-dspic33-pic32mm-1.171.5/pic24-dspic33-pic32mm-1.171.5.jar',vendor/'peripheral.jar')
    flash=vendor/'flash';flash.mkdir(exist_ok=True);devices=[]
    with zipfile.ZipFile(vendor/'peripheral.jar') as jar:
        for name in ('flash_transparent.h.ftl','flash_transparent_latch.s.ftl'):
            materialize(jar,'com/microchip/mcc/mcu16/modules/flash/'+name,flash/name)
        for name in ('PIC24FJ64GA002','PIC24FJ256GB106'):
            data=jar.read('com/microchip/mcc/mcu16/resources/devices/'+name+'_description.xml')
            (vendor/(name+'.xml')).write_bytes(data)
            xml=ET.fromstring(data);properties={p.get('name'):p.get('value') for p in xml.findall('.//property')}
            devices.append({'name':name,**{key:properties[key] for key in ('AIVT_TYPE','BOOT_SEGMENT','DUAL_BOOT','DUAL_PARTITION','CODE_GUARD')}})
    save(out/'device-properties.json',devices)
    support=run([args.jjs,'-cp',vendor/'bootloader.jar',FIXTURE/'support.js','--',out/'device-properties.json'],out/'device-support.log')
    supported=json.loads(support.stdout)
    if not all(d['supported'] for d in supported):raise ValueError('official device support checker rejects target')
    host=read_asset(args.cache,'mcbootflash.zip');host_prefix='mcbootflash-'+HOST_REV+'/'
    host_license=host.read(host_prefix+'LICENSE').decode()
    protocol=host.read(host_prefix+'src/mcbootflash/protocol.py').decode()
    flash_host=host.read(host_prefix+'src/mcbootflash/flash.py').decode()
    required={}
    for node in ast.walk(ast.parse(protocol)):
        if isinstance(node,ast.ClassDef) and node.name=='CommandCode':
            required={n.targets[0].id:ast.literal_eval(n.value) for n in node.body if isinstance(n,ast.Assign)}
    if required!={'READ_VERSION':0,'READ_FLASH':1,'WRITE_FLASH':2,'ERASE_FLASH':3,'CALC_CHECKSUM':8,'RESET_DEVICE':9,'SELF_VERIFY':10,'GET_MEMORY_ADDRESS_RANGE':11}:raise ValueError('pinned host protocol changed')
    if 'GET_MEMORY_ADDRESS_RANGE' not in flash_host or 'SELF_VERIFY' not in flash_host:raise ValueError('host command requirements changed')
    host_info={'repository':'bessman/mcbootflash','revision':HOST_REV,'license':'MIT','license_sha256':sha(host_license.encode()),
               'header_bytes':11,'command_codes':required,'unlock_key':0x00AA0055,'source_review_only':True,
               'packet16_write_payload_bytes':4,'packet256_write_payload_bytes':244,
               'requires_device_memory_range_and_self_verify':True,'optional_checksum_disabled_in_minimum_probe':True,
               'current_P24QP_host_modified_or_deleted':False}
    return vendor,firmware,flash,license_text,supported,host_info


def generate(args,vendor,firmware,flash,license_text,folder,packet,disabled):
    disclaimer='/*\n'+license_text+'\n*/'
    model={'propsMap':{'env':{'productName':'16-bit Bootloader','productVersion':'1.26.1','deviceName':'PIC24FJ64GA002','disclaimer':disclaimer},
        'disabledCommands':disabled,'aivtType':'NON_RELOCATABLE','isFlashTransparent':True,'isCodeProtectEnabled':False,
        'images':[{'name':'BOOT_IMAGE_0','startAddress':'0x400'}],'downloadImage':0,'flashDriverLocation':'memory','commProtocol':'UART1',
        'applicationAddresses':{'limitLow':'0x400','limitHigh':'0xA7FE','downloadLow':'0x400','downloadHigh':'0xA7FE','ivt':'0x4'},
        'verificationApplicationHeaderSize':0,'bootloaderVersion':{'major':'01','minor':'02'},'bootloaderMaxPayload':str(packet),
        'pageSize':'1024','testCoverage':False},'productName':'PIC24 / dsPIC33 / PIC32MM MCUs','productVersion':'1.171.5',
        'selectedDevice':'PIC24FJ64GA002','compiler':'XC16 2.10','tool':'build-only size probe','disclaimer':disclaimer}
    xml=ET.parse(vendor/'PIC24FJ64GA002.xml').getroot()
    for p in xml.findall('.//module[@name="FLASH"]/property'):
        value=p.get('value');model[p.get('name')]=1 if value=='TRUE' else 0 if value=='FALSE' else value
    if (model['FLASH_WORD_WRITE_SIZE_IN_INSTRUCTIONS'],model['FLASH_LATCH_IS_TRANSPARENT'])!=('1',1):raise ValueError('wrong GA002 flash model')
    files={'bootloader/boot_process.c.ftl':'boot/boot_process.c','bootloader/boot_process.h.ftl':'boot/boot_process.h',
           'bootloader/boot_private.h.ftl':'boot/boot_private.h','bootloader/boot_image.h.ftl':'boot/boot_image.h',
           'bootloader/classic/boot_image.c.ftl':'boot/boot_image.c','bootloader/boot_verify_not_blank.c.ftl':'boot/boot_verify_not_blank.c',
           'bootloader/classic/com_adaptor_uart.c.ftl':'boot/com_adaptor_uart.c','bootloader/com_adaptor.h.ftl':'boot/com_adaptor.h',
           'boot_config.h.ftl':'boot/boot_config.h'}
    jobs=[{'root':str(firmware),'template':src,'output':str(folder/dest)} for src,dest in files.items()]
    jobs += [{'root':str(flash),'template':src,'output':str(folder/dest)} for src,dest in [('flash_transparent.h.ftl','memory/flash.h'),('flash_transparent_latch.s.ftl','memory/flash.s')]]
    save(folder/'profile.json',{'model':model,'jobs':jobs})
    run([args.jjs,'-cp',vendor/'freemarker.jar',FIXTURE/'render.js','--',folder/'profile.json'],folder/'render.log')
    path=folder/'boot/boot_image.c';path.write_text(path.read_text(encoding='utf-8').replace('const static struct IMAGE','static const struct IMAGE'),encoding='utf-8')


def build(args,folder,diagnostic,gc,extra,github=False):
    sources=[folder/'probe_board.c',folder/'boot/boot_process.c']
    if not github:sources.append(folder/'boot/boot_image.c')
    sources += [folder/'boot/boot_verify_not_blank.c',folder/'boot/com_adaptor_uart.c',folder/'memory/flash.s',ROOT/'v3/config.c']
    result={}
    for label,linker in [('strict',ROOT/'v3/p24FJ64GA002.gld'),('diagnostic',diagnostic)]:
        flags=['-mcpu=24FJ64GA002','-O1','-msmall-code','-Wall','-Wextra','-Werror','-std=gnu99','-DMCC_SIZE_PROBE=1','-I'+str(folder)]+extra
        if gc:flags+=['-ffunction-sections','-fdata-sections']
        command=[args.xc16+'gcc']+flags+['-Wl,--script='+str(linker)+',-Map='+str(folder/(label+'.map'))+(',--gc-sections' if gc else '')]+sources+['-o',folder/(label+'.elf')]
        compiled=run(command,folder/(label+'.log'),True)
        result[label+'_exit_code']=compiled.returncode
        if label=='strict':
            result['strict_capacity_rejection']='Could not allocate program memory' in compiled.stderr
            if compiled.returncode and not result['strict_capacity_rejection']:raise RuntimeError('strict build failed for a non-size reason')
        else:
            if compiled.returncode:raise RuntimeError('diagnostic build failed')
            result.update(parse_map((folder/'diagnostic.map').read_text()))
            result['restricted_optimization_request']='restricted license' in compiled.stdout+compiled.stderr
    if result['pc_units']>1016 and result['strict_exit_code']==0:raise ValueError('fixed budget was not enforced')
    result['gap_pc']=max(0,result['pc_units']-1016);result['gap_physical_bytes']=result['gap_pc']*3//2
    result['fits_existing_region']=result['strict_exit_code']==0
    result['projected_end_from_existing_origin']=0xA800+result['occupied_span_pc']
    result['hypothetical_upward_growth_overlap']={
        'reserved_version_configuration_tail_pc':max(0,min(result['projected_end_from_existing_origin'],0xAC00)-0xABF8),
        'past_device_flash_end_pc':max(0,result['projected_end_from_existing_origin']-0xAC00)}
    result['diagnostic_link_overlaps_application_only_for_measurement']=True
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--xc16',default=os.environ.get('XC16','xc16-'))
    parser.add_argument('--jjs',default=shutil.which('jjs'))
    parser.add_argument('--output',type=Path,default=ROOT/'tests/build/mcc-v3-fit')
    parser.add_argument('--cache',type=Path,default=ROOT/'tests/build/mcc-v3-fit/cache')
    parser.add_argument('--report',type=Path)
    args=parser.parse_args()
    if not args.jjs:parser.error('Java 8 jjs is required; supply --jjs')
    args.output=args.output.resolve();args.cache=args.cache.resolve()
    protected=[ROOT/'v3'/name for name in ('p24qp.s','Makefile','p24FJ64GA002.gld','config.c','host/p24qp.py','host/devices.yaml')]
    protected.append(ROOT.parent/'Firmware/p24FJ64GA002.gld')
    unchanged={str(p.relative_to(ROOT.parent)):sha(p.read_bytes()) for p in protected}
    vendor,firmware,flash,license_text,supported,host=prepare(args)
    compiler=run([args.xc16+'gcc','--version'],args.output/'compiler-version.log')
    gld=(ROOT/'v3/p24FJ64GA002.gld').read_text()
    if 'ORIGIN = 0xA800,         LENGTH = 0x3F8' not in gld:raise ValueError('production region changed')
    diagnostic=args.output/'diagnostic.gld'
    diagnostic.write_text(gld.replace('ORIGIN = 0xA800,         LENGTH = 0x3F8','ORIGIN = 0x8800,         LENGTH = 0x23F8').replace('__CODE_BASE = 0xA800;','__CODE_BASE = 0x8800;').replace('__CODE_LENGTH = 0x3F8;','__CODE_LENGTH = 0x23F8;'))
    results=[]
    for name,packet,disabled,gc,split,extra in CASES:
        folder=args.output/name;folder.mkdir(exist_ok=True)
        generate(args,vendor,firmware,flash,license_text,folder,packet,disabled)
        for file in ('probe_board.c','uart1.h'):shutil.copy2(FIXTURE/file,folder/file)
        if name=='inline16':
            path=folder/'uart1.h';path.write_text(path.read_text().replace('static inline','static inline __attribute__((always_inline))'))
        if split:
            path=folder/'memory/flash.s'
            path.write_text(re.sub(r'(?m)^(\s*)\.type\s+(_FLASH_\w+),\s*@function',lambda m:m[1]+'.section .NVM_flash.'+m[2]+', code\n'+m[0],path.read_text(encoding='utf-8')),encoding='utf-8')
        info=build(args,folder,diagnostic,gc,extra)
        info.update(case=name,source='official_1.26.1_templates',packet_bytes=packet,disabled_commands=disabled,gc_sections=gc,split_flash_sections=split,force_inline_UART=name=='inline16',extra_flags=extra)
        results.append(info);print(json.dumps({k:info[k] for k in ('case','pc_units','physical_bytes','static_ram_bytes','gap_pc','fits_existing_region')}),flush=True)
    for name,packet,gc in [('github256',256,False),('github32-gc',32,True)]:
        folder=args.output/name;(folder/'boot').mkdir(parents=True,exist_ok=True);(folder/'memory').mkdir(exist_ok=True)
        for path in (vendor/'lab1').iterdir():shutil.copy2(path,folder/'boot'/path.name)
        for file in ('probe_board.c','uart1.h'):shutil.copy2(FIXTURE/file,folder/file)
        for file in ('flash.s','flash.h'):shutil.copy2(args.output/('split16' if gc else 'default256')/'memory'/file,folder/'memory'/file)
        path=folder/'memory/flash.h';path.write_text(path.read_text(encoding='utf-8')+'\nstatic inline bool FLASH_WriteDoubleWord24(uint32_t a,uint32_t x,uint32_t y) { return FLASH_WriteWord24(a,x) && FLASH_WriteWord24(a+2,y); }\n',encoding='utf-8')
        path=folder/'boot/boot_process.c';path.write_text(path.read_text(encoding='utf-8').replace('const static struct IMAGE','static const struct IMAGE').replace('.startAddress = 0x1800','.startAddress = 0x400'),encoding='utf-8')
        path=folder/'boot/boot_process.h';path.write_text(path.read_text(encoding='utf-8').replace('#define BOOT_IMAGE_SIZE 0x14000','#define BOOT_IMAGE_SIZE (BOOT_CONFIG_DOWNLOAD_HIGH-BOOT_CONFIG_DOWNLOAD_LOW+2UL)'),encoding='utf-8')
        path=folder/'boot/boot_config.h';path.write_text(path.read_text(encoding='utf-8').replace('0x1800','0x400').replace('0x157FE','0xA7FE').replace('0x1A00','0x4').replace('#define BOOT_CONFIG_MAX_PACKET_SIZE 0x100','#define BOOT_CONFIG_MAX_PACKET_SIZE '+str(packet)),encoding='utf-8')
        info=build(args,folder,diagnostic,gc,[],True)
        info.update(case=name,source='official_GitHub_Lab1_1.19.0',packet_bytes=packet,gc_sections=gc,GA705_to_GA002_word_pair_adapter=True)
        results.append(info);print(json.dumps({k:info[k] for k in ('case','pc_units','physical_bytes','static_ram_bytes','gap_pc','fits_existing_region')}),flush=True)
    best=min((r for r in results if not r['restricted_optimization_request']),key=lambda r:r['pc_units'])
    if unchanged!={str(p.relative_to(ROOT.parent)):sha(p.read_bytes()) for p in protected}:raise ValueError('production input changed during measurement')
    core=sum(s['pc_units'] for s in best['sections'] if s['name'].startswith('.text.')
             and s['name']!='.text.main' and not s['name'].startswith(('.text.BOOT_COM_','.text.UART1_')))
    startup=sum(s['pc_units'] for s in best['sections'] if s['name']=='.text')
    baseline_path=ROOT/'v3/build/bpv3-bootloader.map'
    baseline=parse_map(baseline_path.read_text()) if baseline_path.exists() else None
    report={'target':'PIC24FJ64GA002','build_only':True,'hardware_verified':False,'full_MCC_GUI_generation_performed':False,
            'compiler_version':compiler.stdout.splitlines()[0],'MCC_library_version':'1.26.1','peripheral_library_version':'1.171.5',
            'official_FreeMarker_templates_rendered':True,'source_pins':{n:{'url':u,'sha256':s} for n,(u,s) in ASSETS.items()},
            'GitHub_original_device':'PIC24FJ128GA705','GitHub_revision':LAB_REV,'official_device_checker':supported,
            'firmware_license':{'Microchip_products_only':True,'OSI_open_source_license':False,'Apache_relicensing':False,'license_sha256':sha(license_text.encode())},
            'host':host,'existing_budget_pc':1016,'existing_budget_physical_bytes':1524,'P24QP_untouched':True,
            'P24QP_existing_build':baseline,
            'unchanged_production_input_sha256':unchanged,
            'measurement_omissions':['firmware_RAM_signature_entry','entry_strap_settle_delay','UART_error_deadlines','reset_page_preservation','relocated_reset_commit','generated_clock_pin_trap_drivers','generated_interrupt_remapping_and_memory_reservation'],
            'model_limitations':{'optimistic_polled_UART':True,'single_image_nonblank_verification':True,'no_crypto':True,
                'stock_generated_memory_reservation_not_used_with_upper_boot_linker':True,'stock_config_app_low':0x400,
                'existing_application_low':0x200,'existing_relocated_entry':0xA7FC,'stock_reset_at_programmable_low':True,
                'board_map_integration_still_required':True,'packet16_GUI_minimum_not_asserted':True},
            'cases':results,'best_case':best['case'],'best_pc':best['pc_units'],'best_gap_pc':best['gap_pc'],
            'best_gap_physical_bytes':best['gap_physical_bytes'],'best_static_ram_bytes':best['static_ram_bytes'],
            'best_protocol_and_image_engine_pc_excluding_UART_flash_driver_startup':core,
            'best_startup_and_C_library_text_pc':startup,
            'optimistic_zero_startup_library_text_remaining_pc':best['pc_units']-startup,
            'optimistic_zero_startup_library_text_gap_pc':max(0,best['pc_units']-startup-1016),
            'minimum_code_reduction_percent':round(100*best['gap_pc']/best['pc_units'],3),
            'upper_loader_allocation_options':allocation(best['pc_units']),
            'page_aligned_MCC_app_low_allocation_options':allocation(best['pc_units'],app_low=0x400),
            'bounded_reduction_observed_pc':results[0]['pc_units']-best['pc_units'],
            'minimum_write_requests_ratio_packet16_vs256':61,
            'minimum_probe_integrity':{'nonblank_self_verify_only':True,'host_READ_FLASH_disabled':True,'host_CALC_CHECKSUM_disabled':True,'driver_checks_WRERR_not_data_readback':True},
            'remaining_fixed_budget_change_required':{'minimum_additional_code_cut_pc':best['gap_pc'],
                'minimum_additional_code_cut_physical_bytes':best['gap_physical_bytes'],
                'major_engine_rewrite_fit_measured':False,'further_paid_optimization_fit_measured':False,
                'stock_generated_application_reset_contract_matches_existing_relocated_entry':False},
            'paid_size_optimization_available':not next(r for r in results if r['case']=='size16')['restricted_optimization_request'],'production_loader_or_app_partition_changed':False,
            'Python_host_deleted':False,'PR_text_updated':False,
            'decision':'measured_core_fits_requires_board_integration_review' if best['fits_existing_region'] else 'not_fit_existing_region_even_with_optimistic_bounded_reductions'}
    save(args.output/'result.json',report)
    if args.report:
        compact=copy.deepcopy(report)
        for case in compact['cases']:
            if case['case']!=best['case']:case.pop('sections')
        args.report.parent.mkdir(parents=True,exist_ok=True);save(args.report,compact)
    print(json.dumps({k:report[k] for k in ('decision','best_case','best_pc','best_gap_pc','best_gap_physical_bytes','best_static_ram_bytes')}),flush=True)


if __name__=='__main__':main()
