def can_build(env, platform):
    return True


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use any of its classes (needs the module opt-in of the build system).
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "CSV",
        "CSVExporter",
        "CSVDialect",
        "CSVAsyncTask",
        "CSVChunkProcessor",
        "CSVRowModel",
        "CSVImporter",
        "CSVTable",
        "CSVIndex",
        "CSVWriter",
        "CSVReader",
        "DSVExporter",
        "DSVImporter",
        "DSVWriter",
        "DSVReader",
        "ResourceImporterCSV",
    ]


def get_doc_path():
    return "doc_classes"
