// SPDX-License-Identifier: Apache-2.0
var Files=Java.type('java.nio.file.Files');
var Paths=Java.type('java.nio.file.Paths');
var input=JSON.parse(String(new java.lang.String(Files.readAllBytes(Paths.get(arguments[0])),'UTF-8')));
var Props=Java.type('com.microchip.bootloader16.deps.DeviceProperties');
var Checker=Java.type('com.microchip.bootloader16.mcc.device.DeviceSupportChecker');
var Aivt=Java.type('com.microchip.bootloader16.deps.DeviceProperties$Aivt');
var Boot=Java.type('com.microchip.bootloader16.deps.DeviceProperties$BootSegment');
var Dual=Java.type('com.microchip.bootloader16.deps.DeviceProperties$DualBoot');
var Partition=Java.type('com.microchip.bootloader16.deps.DeviceProperties$DualPartition');
var Guard=Java.type('com.microchip.bootloader16.deps.DeviceProperties$CodeGuard');
var output=[];
for each(var device in input) {
    var type=Java.extend(Props,{
        getName:function(){return device.name;},
        getAivt:function(){return Aivt.valueOf(device.AIVT_TYPE);},
        getBootSegment:function(){return Props.fromBoolean(device.BOOT_SEGMENT==='TRUE',Boot.class);},
        getDualBoot:function(){return Props.fromBoolean(device.DUAL_BOOT==='TRUE',Dual.class);},
        getDualPartition:function(){return Props.fromBoolean(device.DUAL_PARTITION==='TRUE',Partition.class);},
        getCodeGuard:function(){return Props.fromString(device.CODE_GUARD,Guard.class);}
    });
    var properties=new type();
    output.push({device:device.name,supported:Checker.isDeviceSupported(properties),interruptSelection:Checker.doesAllowInterruptSelection(properties)});
}
print(JSON.stringify(output,null,2));
