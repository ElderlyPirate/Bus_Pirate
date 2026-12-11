// SPDX-License-Identifier: Apache-2.0
var File=Java.type('java.io.File');
var Files=Java.type('java.nio.file.Files');
var Paths=Java.type('java.nio.file.Paths');
var Writer=Java.type('java.io.OutputStreamWriter');
var Output=Java.type('java.io.FileOutputStream');
var Configuration=Java.type('freemarker.template.Configuration');
var Handler=Java.type('freemarker.template.TemplateExceptionHandler');
var input=JSON.parse(String(new java.lang.String(Files.readAllBytes(Paths.get(arguments[0])),'UTF-8')));
var cfg=new Configuration(Configuration.VERSION_2_3_23);
cfg.setDefaultEncoding('UTF-8');cfg.setNumberFormat('computer');
cfg.setTemplateExceptionHandler(Handler.RETHROW_HANDLER);cfg.setLogTemplateExceptions(false);
for(var i=0;i<input.jobs.length;i++) {
    var job=input.jobs[i];cfg.setDirectoryForTemplateLoading(new File(job.root));
    var target=new File(job.output);target.getParentFile().mkdirs();
    var writer=new Writer(new Output(target),'UTF-8');
    try {cfg.getTemplate(job.template).process(Java.asJSONCompatible(input.model),writer);}
    finally {writer.close();}
}
