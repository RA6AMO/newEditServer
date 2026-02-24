-- V9: файлы версий техпроцесса.
-- Взаимодействие:
-- - Требует public.tech_process_versions из V8 (version_id FK).
-- - Хранит MinIO-ссылки (bucket/object_key) и роль файла для каждой версии.
CREATE TABLE IF NOT EXISTS public.tech_process_files (
    -- id: первичный ключ файла
    id BIGSERIAL PRIMARY KEY,

    -- version_id: ссылка на версию техпроцесса
    version_id BIGINT NOT NULL REFERENCES public.tech_process_versions(id) ON DELETE CASCADE,

    -- роль файла (kompas_source, pdf_view, attachment и т.п.)
    file_role TEXT NOT NULL,

    -- ссылка на файл в MinIO
    bucket TEXT NOT NULL,
    object_key TEXT NOT NULL,
    filename_original TEXT NULL,
    mime_type TEXT NULL,
    size_bytes BIGINT NULL,

    -- основной файл внутри роли
    is_primary BOOLEAN NOT NULL DEFAULT false,

    -- служебные поля
    notes TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT tech_process_files_size_nonnegative_chk
      CHECK (size_bytes IS NULL OR size_bytes >= 0)
);

CREATE INDEX IF NOT EXISTS idx_tech_process_files_version_id
    ON public.tech_process_files (version_id);

CREATE INDEX IF NOT EXISTS idx_tech_process_files_version_role
    ON public.tech_process_files (version_id, file_role);

-- в рамках одной версии и роли может быть только один активный primary-файл
CREATE UNIQUE INDEX IF NOT EXISTS ux_tech_process_files_primary_per_role_active
    ON public.tech_process_files (version_id, file_role)
    WHERE is_primary = true AND is_deleted = false;

CREATE INDEX IF NOT EXISTS idx_tech_process_files_soft_delete
    ON public.tech_process_files (is_deleted, deleted_at);

-- Trigger function: sync_file_version_quantity
-- Что делает:
-- - AFTER INSERT: пересчитывает количество файлов для NEW.version_id.
-- - AFTER UPDATE: если version_id изменился, пересчитывает для OLD.version_id и NEW.version_id.
-- - AFTER DELETE: пересчитывает количество файлов для OLD.version_id.
-- Важно:
-- - Считает все записи (включая is_deleted = true), по требованиям бизнес-логики.
CREATE OR REPLACE FUNCTION public.sync_file_version_quantity()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    UPDATE public.tech_process_versions v
       SET file_version_quantity = (
         SELECT COUNT(*)::BIGINT
           FROM public.tech_process_files f
          WHERE f.version_id = NEW.version_id
       )
     WHERE v.id = NEW.version_id;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.version_id <> OLD.version_id) THEN
      UPDATE public.tech_process_versions v
         SET file_version_quantity = (
           SELECT COUNT(*)::BIGINT
             FROM public.tech_process_files f
            WHERE f.version_id = OLD.version_id
         )
       WHERE v.id = OLD.version_id;

      UPDATE public.tech_process_versions v
         SET file_version_quantity = (
           SELECT COUNT(*)::BIGINT
             FROM public.tech_process_files f
            WHERE f.version_id = NEW.version_id
         )
       WHERE v.id = NEW.version_id;
    END IF;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    UPDATE public.tech_process_versions v
       SET file_version_quantity = (
         SELECT COUNT(*)::BIGINT
           FROM public.tech_process_files f
          WHERE f.version_id = OLD.version_id
       )
     WHERE v.id = OLD.version_id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_file_version_quantity ON public.tech_process_files;

CREATE TRIGGER trg_sync_file_version_quantity
AFTER INSERT OR UPDATE OR DELETE ON public.tech_process_files
FOR EACH ROW
EXECUTE FUNCTION public.sync_file_version_quantity();

-- первичная синхронизация кэша на случай предзаполненных данных
UPDATE public.tech_process_versions v
   SET file_version_quantity = (
     SELECT COUNT(*)::BIGINT
       FROM public.tech_process_files f
      WHERE f.version_id = v.id
   );
