-- V7: blueprint-данные деталей (1:N) и кэш-счетчик количества blueprint-записей.
-- Взаимодействие:
-- - Требует public.details_catalog из V5.
-- - Использует public.global_object_registry из V3 (global_id + sync-триггер).
-- - Поддерживает details_catalog.blueprint_details_count через триггер при INSERT/UPDATE/DELETE.
CREATE TABLE IF NOT EXISTS public.blueprint_details (
    -- id: первичный ключ blueprint-записи
    id BIGSERIAL PRIMARY KEY,
    -- global_id: глобальный идентификатор записи из реестра
    global_id BIGINT NOT NULL,

    -- detail_id: ссылка на деталь
    detail_id BIGINT NOT NULL REFERENCES public.details_catalog(id) ON DELETE CASCADE,

    -- базовая идентификация blueprint-записи
    blueprint_code TEXT NULL,
    blueprint_name TEXT NULL,
    revision TEXT NOT NULL,
    version_num INTEGER NOT NULL DEFAULT 1,
    status TEXT NOT NULL DEFAULT 'черновик',

    -- ссылка на файл в MinIO
    -- На этапе bootstrap в /row/addRow файл ещё не загружен, поэтому поля nullable.
    bucket TEXT NULL,
    object_key TEXT NULL,
    filename_original TEXT NULL,
    mime_type TEXT NULL,
    size_bytes BIGINT NULL,

    -- даты действия и пояснения
    effective_from TIMESTAMPTZ NULL,
    effective_to TIMESTAMPTZ NULL,
    notes TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT blueprint_details_global_id_uniq UNIQUE (global_id),
    CONSTRAINT blueprint_details_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id),
    CONSTRAINT blueprint_details_version_positive_chk
      CHECK (version_num > 0),
    CONSTRAINT blueprint_details_file_size_nonnegative_chk
      CHECK (size_bytes IS NULL OR size_bytes >= 0),
    CONSTRAINT blueprint_details_dates_chk
      CHECK (effective_to IS NULL OR effective_from IS NULL OR effective_to > effective_from)
);

CREATE INDEX IF NOT EXISTS idx_blueprint_details_detail_id
    ON public.blueprint_details (detail_id);

CREATE INDEX IF NOT EXISTS idx_blueprint_details_detail_status
    ON public.blueprint_details (detail_id, status);

CREATE INDEX IF NOT EXISTS idx_blueprint_details_soft_delete
    ON public.blueprint_details (is_deleted, deleted_at);

-- Trigger function: sync_blueprint_details_to_registry
-- Что делает:
-- - BEFORE INSERT: гарантирует наличие записи в global_object_registry для
--   object_type='blueprint_detail' и записывает полученный global_id в NEW.global_id.
-- - BEFORE DELETE: удаляет запись из global_object_registry для удаляемой blueprint-записи.
CREATE OR REPLACE FUNCTION public.sync_blueprint_details_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.blueprint_details_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('blueprint_detail', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'blueprint_detail', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'blueprint_detail'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_blueprint_details_to_registry ON public.blueprint_details;

CREATE TRIGGER trg_sync_blueprint_details_to_registry
BEFORE INSERT OR DELETE ON public.blueprint_details
FOR EACH ROW
EXECUTE FUNCTION public.sync_blueprint_details_to_registry();

-- Trigger function: sync_blueprint_details_count
-- Что делает:
-- - AFTER INSERT:
--   пересчитывает и записывает актуальное количество НЕ удаленных (is_deleted=false)
--   blueprint-записей для NEW.detail_id в details_catalog.blueprint_details_count.
-- - AFTER UPDATE:
--   если blueprint-запись перенесли на другую деталь (detail_id изменился), пересчитывает
--   счетчик и для OLD.detail_id, и для NEW.detail_id.
--   В остальных случаях пересчитывает счетчик для NEW.detail_id.
-- - AFTER DELETE:
--   пересчитывает счетчик для OLD.detail_id.
CREATE OR REPLACE FUNCTION public.sync_blueprint_details_count()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    UPDATE public.details_catalog d
       SET blueprint_details_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.blueprint_details x
          WHERE x.detail_id = NEW.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = NEW.detail_id;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.detail_id <> OLD.detail_id) THEN
      UPDATE public.details_catalog d
         SET blueprint_details_count = (
           SELECT COUNT(*)::BIGINT
             FROM public.blueprint_details x
            WHERE x.detail_id = OLD.detail_id
              AND x.is_deleted = false
         )
       WHERE d.id = OLD.detail_id;
    END IF;

    UPDATE public.details_catalog d
       SET blueprint_details_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.blueprint_details x
          WHERE x.detail_id = NEW.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = NEW.detail_id;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    UPDATE public.details_catalog d
       SET blueprint_details_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.blueprint_details x
          WHERE x.detail_id = OLD.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = OLD.detail_id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_blueprint_details_count ON public.blueprint_details;

CREATE TRIGGER trg_sync_blueprint_details_count
AFTER INSERT OR UPDATE OR DELETE ON public.blueprint_details
FOR EACH ROW
EXECUTE FUNCTION public.sync_blueprint_details_count();
